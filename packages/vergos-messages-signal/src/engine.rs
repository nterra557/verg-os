use std::cell::{Cell, RefCell};
use std::collections::{HashMap, HashSet};
use std::path::PathBuf;
use std::rc::Rc;
use std::time::Duration;

use chrono::{DateTime, Utc};
use fmanager::{LinkSetup, Manager, ManagerHandle, SetupDecision, SignalClient, Synced};
use fstore::DirectPresageWrapperStore;
use ftypes::{
    AccountId, AmendmentMessageContent, Attachment, AttachmentOrPointer, AttachmentProperties, Contact, DeletionMessage, EditMessage, ErrorKind,
    MainMessageContent, MessageId, MetaMessageContent, Quote, QuoteKind, ReactionMessage, ReactionOperation, ReceiptKind, ReceiptMessage, ReceivedMessage, ReceivedMessageContent, RichMessage, Role, SignalServers, Store, TextMessage,
    Thread, ThreadId, Timer, TypingAction, TypingMessage,
};
use futures::StreamExt;
use libsignal_service::configuration::{Endpoint, ServiceCredentials};
use libsignal_service::prelude::ProfileKey;
use libsignal_service::protocol::ServiceId;
use libsignal_service::push_service::{HttpAuthOverride, PushService};
use presage::proto::attachment_pointer::AttachmentIdentifier;
use presage::proto::sync_message::attachment_backfill_response::{Data as FilesData, attachment_data::Data as FileData};
use presage::proto::sync_message::{self, AttachmentBackfillResponse as Files};
use presage::proto::{AttachmentPointer, SyncMessage};
use reqwest::Method;
use serde_json::{Value, json};
use tokio::sync::{Notify, mpsc};
use url::Url;

use crate::history::{self, Brought, Reader, Unreadable};
use crate::shelf::{Offer, Shelf, Unsent};
use crate::{say, shown};

type S = DirectPresageWrapperStore;

const SERVERS: libsignal_service::configuration::SignalServers = libsignal_service::configuration::SignalServers::Production;

const DAY: i64 = 86_400_000;
/// How libsignal-service says that a file is not on the server.
const NOT_THERE: &str = "Not found";
/// Opened pictures are kept in memory only, and only so many of them.
const KEPT: u64 = 256 << 20;
/// Signal says again that somebody is writing before this is over.
const WRITING: Duration = Duration::from_secs(15);
/// Making an archive of years of chats takes a phone a while, and it can be
/// put down meanwhile.
const PATIENCE: i64 = 2 * 3_600_000;
/// Signal keeps the archive for longer, but by then something is wrong.
const HOLD: i64 = 2 * DAY;
/// The phone says at once that it is there, and then has to upload.
const SILENCE: Duration = Duration::from_secs(30);
const UPLOAD: Duration = Duration::from_secs(600);
/// How many messages' files the phone is asked for at a time.
const AT_ONCE: usize = 3;
/// What Signal's own apps offer first.
const REACTIONS: [&str; 6] = ["❤️", "👍", "👎", "😂", "😮", "😢"];

/// How far the phone is with files that Signal no longer has.
#[derive(Clone, Copy, PartialEq)]
enum Again {
    Queued,
    Asked(std::time::Instant),
    Coming(std::time::Instant),
    /// The phone did not answer.
    Failed,
    /// It does not have them either.
    Lost,
}

struct Account {
    store: S,
    files: PathBuf,
    shelf: RefCell<Shelf>,
    handle: RefCell<Option<ManagerHandle<S>>>,
    own: Cell<Option<AccountId>>,
    state: RefCell<Value>,
    names: RefCell<HashMap<AccountId, String>>,
    threads: RefCell<HashMap<String, Thread>>,
    contacts: RefCell<Vec<Contact>>,
    listed: RefCell<HashSet<String>>,
    changed: RefCell<HashSet<String>>,
    soon: Notify,
    // Names and groups have to be read again.
    stale: Cell<bool>,
    expiry: Notify,
    // Who is writing in a chat, and until when that is believed.
    writing: RefCell<HashMap<String, HashMap<AccountId, std::time::Instant>>>,
    // Those Signal has no picture of.
    faceless: RefCell<HashSet<String>>,
    // When Signal was last asked whether a picture is still the same, and how
    // often one has changed since, which Messages is told in the picture's name.
    asked_for_face: RefCell<HashMap<String, i64>>,
    new_faces: RefCell<HashMap<String, u32>>,
    one_face: tokio::sync::Mutex<()>,
    cached: sqlx::SqlitePool,
    // How far the phone's history is, as Messages is told.
    history: RefCell<Value>,
    bringing: Cell<bool>,
    // Read on the phone while the history was still on its way.
    read_meanwhile: RefCell<Vec<(String, i64)>>,
    // Files asked for again, by chat and message.
    again: RefCell<HashMap<(String, String), Again>>,
    // Those the phone has not been asked for yet, the latest wanted last.
    queue: RefCell<Vec<(String, String)>>,
}

/// What a chat's history adds to what is known of the chat.
#[derive(Default)]
struct Added {
    last: i64,
    first: i64,
    written: bool,
    unread: Vec<(String, i64)>,
}

enum Stop {
    /// Signal held the line and the phone is not ready.
    NotYet,
    /// It may work a little later.
    Later(&'static str),
    /// The phone said no, or Signal did.
    Refused,
    Failed(&'static str),
}

/// How long a picture is taken to be the same, and how soon Signal is asked
/// again when it could not be, in milliseconds.
const FACE_IS_NEW: i64 = 24 * 60 * 60 * 1000;
const FACE_RETRY: i64 = 10 * 60 * 1000;

fn face_is_due(asked: Option<i64>, now: i64) -> bool {
    asked.is_none_or(|then| now - then >= FACE_IS_NEW)
}

/// presage's own database again, for the one thing it can't be asked to do.
async fn cached(database: &str, key: &str) -> Result<sqlx::SqlitePool, sqlx::Error> {
    let options = database.parse::<sqlx::sqlite::SqliteConnectOptions>()?.pragma("key", format!("'{}'", key.replace('\'', "''"))).foreign_keys(true);
    Ok(sqlx::sqlite::SqlitePoolOptions::new().max_connections(1).connect_lazy_with(options))
}

async fn forget_person(cached: &sqlx::SqlitePool, who: uuid::Uuid) -> Result<(), sqlx::Error> {
    let mut both = cached.begin_with("BEGIN IMMEDIATE").await?;
    sqlx::query("DELETE FROM profiles WHERE uuid = ?").bind(who).execute(&mut *both).await?;
    sqlx::query("DELETE FROM profile_avatars WHERE uuid = ?").bind(who).execute(&mut *both).await?;
    both.commit().await
}

async fn forget_group(cached: &sqlx::SqlitePool, key: &[u8]) -> Result<(), sqlx::Error> {
    sqlx::query("DELETE FROM group_avatars WHERE group_master_key = ?").bind(key).execute(cached).await.map(|_| ())
}

fn now() -> i64 {
    Utc::now().timestamp_millis()
}

fn at(ms: i64) -> DateTime<Utc> {
    DateTime::from_timestamp_millis(ms).unwrap_or(DateTime::UNIX_EPOCH)
}

/// Where opened files go: the session's own folder in memory, never a disk.
fn files_folder() -> PathBuf {
    let base = std::env::var_os("XDG_RUNTIME_DIR").map_or_else(std::env::temp_dir, PathBuf::from);
    base.join("vergos-messages-signal")
}

fn error_name(error: &ftypes::Error) -> &'static str {
    if source_of(error).contains("roof") {
        return "too-often";
    }
    match error.kind() {
        ErrorKind::NoInternet => "offline",
        ErrorKind::RateLimit => "too-often",
        _ => "unknown",
    }
}

/// What went wrong, without what Flare hangs on it, which is the message.
fn source_of(error: &ftypes::Error) -> String {
    let mut out = error.kind().to_string();
    let mut next = std::error::Error::source(error);
    while let Some(e) = next {
        out += ": ";
        out += &e.to_string();
        next = e.source();
    }
    out
}

#[derive(Clone)]
struct Client(Rc<Account>);

impl SignalClient<S> for Client {
    async fn request_setup_decision(&self) -> SetupDecision {
        SetupDecision::Link(LinkSetup { servers: SignalServers::Production, device_name: "VERGOS".into() })
    }

    async fn request_qrcode_scan(&self, mut url: Url) {
        // The phone only asks whether to hand over its chats if it is told
        // that we can take them.
        url.query_pairs_mut().append_pair("capabilities", "backup5");
        self.0.say("scan", json!({"link": url.to_string()}));
    }

    async fn history_offered(&self, key: Option<[u8; 32]>) {
        let mut shelf = self.0.shelf.borrow_mut();
        shelf.offer = key.map(|key| Offer { key, since: now(), ..Default::default() });
        // On disk before anything else: the key is given only once.
        shelf.save();
    }

    async fn request_confirmation_code(&self) -> String {
        String::new()
    }

    async fn setup_complete(&self, handle: ManagerHandle<S>) {
        let a = &self.0;
        a.own.set(Some(handle.own_account_id()));
        *a.handle.borrow_mut() = Some(handle);
        a.read_people().await;
        let own = a.own();
        let number = a.store.registration_data().await.map(|r| r.phone_number.to_string()).unwrap_or_default();
        let name = own.and_then(|own| a.names.borrow().get(&own).cloned()).filter(|n| *n != number).unwrap_or_default();
        let mut ready = json!({"online": false, "name": name, "number": number});
        let offered = a.shelf.borrow().offer.is_some();
        if offered && !a.bringing.get() {
            *a.history.borrow_mut() = json!({"history": "waiting"});
        }
        if let (Value::Object(ready), Value::Object(history)) = (&mut ready, &*a.history.borrow()) {
            ready.extend(history.clone());
        }
        a.say("ready", ready);
        a.tell(None).await;
        if offered && !a.bringing.replace(true) {
            tokio::task::spawn_local(a.clone().bring());
        }
    }

    async fn queue_empty(&self) {
        let a = &self.0;
        a.online(true);
        a.expiry.notify_one();
        if let Some(handle) = a.handle() {
            handle.request_configuration().await;
            if a.contacts.borrow().is_empty() {
                handle.request_contacts_sync().await;
            }
        }
        let a = a.clone();
        tokio::task::spawn_local(async move { a.fetch_keys().await });
    }

    async fn error(&self, error: ftypes::Error) {
        log::warn!("{}", source_of(&error));
        self.0.wrong(&error);
    }

    async fn synced(&self, synced: Synced) {
        let a = &self.0;
        match synced {
            Synced::Read(read) => {
                let read: Vec<_> = read.iter().map(|(who, when)| (shown::person(who), *when)).collect();
                let changed = a.shelf.borrow_mut().read_elsewhere(&read);
                if a.bringing.get() {
                    a.read_meanwhile.borrow_mut().extend(read.iter().cloned());
                }
                a.saw(read.iter().map(|(who, when)| format!("{who}/{when}")));
                a.shelf.borrow().save();
                changed.iter().for_each(|id| a.touch(id));
            }
            Synced::ReadReceipts(on) => {
                a.shelf.borrow_mut().read_receipts = on;
                a.shelf.borrow().save();
            }
            Synced::Typing(on) => {
                a.shelf.borrow_mut().typing = on;
                a.shelf.borrow().save();
            }
            Synced::Contacts => {
                a.faceless.borrow_mut().clear();
                a.people_changed();
            }
            Synced::Files(files) => a.clone().came_again(*files).await,
        }
    }

    async fn on_message(&self, m: ReceivedMessage) {
        if let ReceivedMessageContent::Meta(MetaMessageContent::Typing(typing)) = &m.content {
            self.0.clone().writes(&shown::chat_id(&m.thread), m.id.sender, matches!(typing.action, TypingAction::Started));
        } else {
            self.0.arrived(m).await;
        }
    }
}

impl Account {
    fn new(store: S, cached: sqlx::SqlitePool, files: PathBuf, shelf: Shelf, state: Value) -> Self {
        Self {
            store,
            files,
            shelf: RefCell::new(shelf),
            handle: RefCell::default(),
            own: Cell::new(None),
            state: RefCell::new(state),
            names: RefCell::default(),
            threads: RefCell::default(),
            contacts: RefCell::default(),
            listed: RefCell::default(),
            changed: RefCell::default(),
            soon: Notify::new(),
            stale: Cell::new(false),
            expiry: Notify::new(),
            writing: RefCell::default(),
            faceless: RefCell::default(),
            asked_for_face: RefCell::default(),
            new_faces: RefCell::default(),
            one_face: tokio::sync::Mutex::default(),
            cached,
            history: RefCell::new(json!({})),
            bringing: Cell::new(false),
            read_meanwhile: RefCell::default(),
            again: RefCell::default(),
            queue: RefCell::default(),
        }
    }

    fn say(&self, name: &str, more: Value) {
        let mut state = json!({"type": "state", "state": name, "online": true});
        if let (Value::Object(s), Value::Object(more)) = (&mut state, more) {
            s.extend(more);
        }
        if *self.state.borrow() != state {
            say(&state);
            *self.state.borrow_mut() = state;
        }
    }

    fn online(&self, on: bool) {
        let mut state = self.state.borrow().clone();
        if state["state"] == "ready" {
            state["online"] = json!(on);
            self.say("ready", state);
        }
    }

    fn wrong(&self, error: &ftypes::Error) {
        let source = source_of(error);
        let ready = self.state.borrow()["state"] == "ready";
        if error.kind() == ErrorKind::Unlinked {
            self.say("signed-out", json!({}));
        } else if source.contains("eprecated") || source.contains("499") {
            // Signal turns away programs that have not been updated for long.
            self.say("unavailable", json!({}));
        } else if error.kind() == ErrorKind::NoInternet || source.contains("ebsocket") || source.contains("WebSocket") {
            if ready {
                self.online(false);
            } else {
                self.say("starting", json!({"error": "offline"}));
            }
        }
    }

    fn handle(&self) -> Option<ManagerHandle<S>> {
        self.handle.borrow().clone()
    }

    fn own(&self) -> Option<AccountId> {
        self.own.get()
    }

    /// A chat to tell Messages about, with others that change just then.
    fn touch(&self, id: &str) {
        self.changed.borrow_mut().insert(id.to_owned());
        self.soon.notify_one();
    }

    fn people_changed(&self) {
        self.stale.set(true);
        self.soon.notify_one();
    }

    fn writes(self: Rc<Self>, id: &str, who: AccountId, on: bool) {
        if Some(who) == self.own() {
            return;
        }
        {
            let mut writing = self.writing.borrow_mut();
            let here = writing.entry(id.to_owned()).or_default();
            if on {
                here.insert(who, std::time::Instant::now() + WRITING);
            } else if here.remove(&who).is_none() {
                return;
            }
        }
        self.touch(id);
        if on {
            let id = id.to_owned();
            tokio::task::spawn_local(async move {
                tokio::time::sleep(WRITING + Duration::from_millis(100)).await;
                self.touch(&id);
            });
        }
    }

    fn writing_in(&self, id: &str) -> Vec<String> {
        let now = std::time::Instant::now();
        let names = self.names.borrow();
        let mut who: Vec<String> = self.writing.borrow().get(id).into_iter().flatten().filter(|(_, until)| **until > now).map(|(who, _)| names.get(who).cloned().unwrap_or_default()).collect();
        who.sort();
        who
    }

    fn face_path(&self, id: &str) -> PathBuf {
        self.files.join(format!("face-{}", id.replace(':', "-"))).join("face")
    }

    fn keep_face(&self, id: &str, bytes: &[u8]) -> Option<PathBuf> {
        let path = self.face_path(id);
        self.make_room(bytes.len() as u64);
        std::fs::create_dir_all(path.parent()?).ok()?;
        std::fs::write(&path, bytes).ok()?;
        Some(path)
    }

    fn face_of(&self, id: &str) -> Option<Thread> {
        self.threads.borrow().get(id).cloned().or_else(|| {
            let ThreadId::Contact(who) = shown::thread_of(id)? else { return None };
            self.contacts.borrow().iter().find(|c| c.id.account_id == who).cloned().map(Thread::Contact)
        })
    }

    /// The picture of a person or a group, in the same folder as other files.
    async fn face(self: &Rc<Self>, id: &str) -> Option<String> {
        if face_is_due(self.asked_for_face.borrow().get(id).copied(), now()) {
            self.asked_for_face.borrow_mut().insert(id.to_owned(), now());
            tokio::task::spawn_local(self.clone().look_again(id.to_owned()));
        }
        let path = self.face_path(id);
        if !path.exists() {
            if self.faceless.borrow().contains(id) {
                return None;
            }
            let thread = self.face_of(id)?;
            let bytes = match self.handle()?.thread_avatar(&thread).await {
                Ok(Some(bytes)) if !bytes.is_empty() => bytes,
                Ok(_) => {
                    self.faceless.borrow_mut().insert(id.to_owned());
                    self.touch(id);
                    return None;
                }
                Err(e) => {
                    if source_of(&e).contains(NOT_THERE) {
                        self.faceless.borrow_mut().insert(id.to_owned());
                        self.touch(id);
                    } else {
                        log::warn!("a picture did not come: {}", source_of(&e));
                    }
                    return None;
                }
            };
            self.keep_face(id, &bytes)?;
        }
        Some(path.to_string_lossy().into_owned())
    }

    /// Asks Signal whether a picture is still the same. presage keeps the
    /// first one it gets for good and has no way to let go of one, so it is
    /// taken out of its database here, and put back when Signal can't be
    /// asked just then.
    async fn look_again(self: Rc<Self>, id: String) {
        use presage::store::ContentsStore;
        // One after another, and after the picture there is now was shown.
        let _one = self.one_face.lock().await;
        tokio::time::sleep(Duration::from_secs(2)).await;
        let (Some(thread), Some(handle)) = (self.face_of(&id), self.handle()) else {
            self.asked_for_face.borrow_mut().insert(id, now() - FACE_IS_NEW + FACE_RETRY);
            return;
        };
        let mut store = self.store.presage_store();
        let (before, answer) = match &thread {
            Thread::Contact(c) => {
                let (who, Some(key)) = (c.id.account_id.0.raw_uuid(), c.secrets.profile_key) else { return };
                let profile = store.profile(who, key).await.ok().flatten();
                let picture = store.profile_avatar(who, key).await.ok().flatten();
                if let Err(e) = forget_person(&self.cached, who).await {
                    log::warn!("a kept picture stays: {e}");
                    return;
                }
                let answer = handle.thread_avatar(&thread).await;
                if answer.is_err() {
                    if let Some(profile) = profile {
                        let _ = store.save_profile(who, key, profile).await;
                    }
                    if let Some(picture) = &picture {
                        let _ = store.save_profile_avatar(who, key, picture).await;
                    }
                }
                (picture, answer)
            }
            Thread::Group(g) => {
                let key = g.secrets.master_key;
                let picture = store.group_avatar(key).await.ok().flatten();
                if let Err(e) = forget_group(&self.cached, &key).await {
                    log::warn!("a kept picture stays: {e}");
                    return;
                }
                let answer = handle.thread_avatar(&thread).await;
                if let (true, Some(picture)) = (answer.is_err(), &picture) {
                    let _ = store.save_group_avatar(key, picture).await;
                }
                (picture, answer)
            }
        };
        match answer {
            Ok(after) => {
                let after = after.filter(|a| !a.is_empty());
                if after == before.filter(|b| !b.is_empty()) {
                    return;
                }
                match after {
                    Some(bytes) => {
                        if self.keep_face(&id, &bytes).is_none() {
                            return;
                        }
                        self.faceless.borrow_mut().remove(&id);
                    }
                    None => {
                        let _ = std::fs::remove_file(self.face_path(&id));
                        self.faceless.borrow_mut().insert(id.clone());
                    }
                }
                *self.new_faces.borrow_mut().entry(id.clone()).or_default() += 1;
                self.touch(&id);
            }
            Err(e) => {
                log::warn!("a picture was not looked at again: {}", source_of(&e));
                self.asked_for_face.borrow_mut().insert(id, now() - FACE_IS_NEW + FACE_RETRY);
            }
        }
    }

    /// What Messages asks for a picture by. It keeps a picture under its
    /// name, so a new one needs another.
    fn face_name(&self, id: &str) -> String {
        match self.new_faces.borrow().get(id) {
            Some(n) => format!("face:{id}?{n}"),
            None => format!("face:{id}"),
        }
    }

    async fn find(&self, id: &str, message: &str) -> Option<RichMessage> {
        let wanted = shown::message_of(message)?;
        self.between(shown::thread_of(id)?, wanted.timestamp.timestamp_millis()).await.into_iter().find(|m| m.id == wanted)
    }

    /// Something that goes with a message there already.
    async fn amend(&self, id: &str, what: AmendmentMessageContent, name: &str) {
        let Some(thread) = shown::thread_of(id) else { return };
        let sent = match self.handle() {
            Some(handle) => handle.send_answered(thread, ReceivedMessageContent::Amendment(what), at(now())).await.map_err(|e| {
                log::warn!("not sent: {}", source_of(&e));
                self.wrong(&e);
            }),
            None => Err(()),
        };
        if sent.is_err() {
            say(&json!({"type": "refused", "chat": id, "error": name}));
        }
    }

    async fn can(&self, id: &str, message: &str) -> Value {
        let Some(m) = self.find(id, message).await else {
            return json!({"reply": false, "edit": false, "delete": true, "everyone": false, "reactions": []});
        };
        // Signal takes neither from a message older than a day.
        let mine = Some(m.id.sender) == self.own() && now() - m.id.timestamp.timestamp_millis() < DAY;
        let bare = matches!(&m.content.inner, MainMessageContent::Text(t) if t.attachments.is_empty() && t.body.is_some());
        json!({"reply": true, "edit": mine && bare, "delete": true, "everyone": mine, "reactions": REACTIONS})
    }

    async fn typing(&self, id: &str, on: bool) {
        let told = {
            let shelf = self.shelf.borrow();
            shelf.typing && (id.starts_with("g:") || shelf.chats.get(id).is_some_and(|c| c.written))
        };
        let (Some(thread), Some(handle), true) = (shown::thread_of(id), self.handle(), told) else { return };
        let action = if on { TypingAction::Started } else { TypingAction::Stopped };
        let content = ReceivedMessageContent::Meta(MetaMessageContent::Typing(TypingMessage { timestamp: at(now()), action }));
        if let Err(e) = handle.send_answered(thread, content, at(now())).await {
            log::warn!("typing was not told: {}", source_of(&e));
        }
    }

    async fn read_people(&self) {
        let contacts = self.store.contacts().await.unwrap_or_default();
        let mut names = HashMap::new();
        for c in &contacts {
            names.insert(c.id.account_id, c.title().unwrap_or_default());
        }
        let threads = self.store.threads().await.unwrap_or_default();
        *self.threads.borrow_mut() = threads.into_iter().map(|t| (shown::chat_id(&t.id()), t)).collect();
        *self.names.borrow_mut() = names;
        *self.contacts.borrow_mut() = contacts;
    }

    async fn between(&self, thread: ThreadId, from: i64) -> Vec<RichMessage> {
        let Ok(stream) = self.store.messages(thread, at(from)..).await else { return Vec::new() };
        futures::pin_mut!(stream);
        let mut found = Vec::new();
        while let Some(m) = stream.next().await {
            match m {
                Ok(m) => found.push(m),
                Err(e) => log::warn!("a message could not be read: {}", source_of(&e)),
            }
        }
        found.sort_by_key(|m| m.id.timestamp);
        found
    }

    fn message(&self, m: &RichMessage) -> Option<Value> {
        shown::message(m, self.own()?, m.thread.group().is_some(), &self.names.borrow())
    }

    /// The newest message, found once and then remembered.
    async fn newest(&self, id: &str, thread: ThreadId) -> Option<Value> {
        let known = self.shelf.borrow().chats.get(id).and_then(|c| c.last);
        if known == Some(0) {
            return None;
        }
        if let Some(last) = known
            && let Some(m) = self.between(thread, last).await.iter().rev().find_map(|m| self.message(m))
        {
            return Some(m);
        }
        let all: Vec<Value> = self.between(thread, 0).await.iter().filter_map(|m| self.message(m)).collect();
        let time = |m: Option<&Value>| m.and_then(|m| m["time"].as_i64()).unwrap_or(0);
        let mut shelf = self.shelf.borrow_mut();
        let chat = shelf.chat(id);
        chat.last = Some(time(all.last()));
        chat.first = time(all.first());
        chat.written = chat.written || all.iter().any(|m| m["out"] == true);
        all.last().cloned()
    }

    /// None for a chat without anything in it, which Signal has for every
    /// person it knows.
    async fn describe(&self, id: &str, whole: bool) -> Option<Value> {
        let thread = shown::thread_of(id)?;
        let own = self.own()?;
        let last = self.newest(id, thread).await;
        let about = self.threads.borrow().get(id).cloned();
        let chat = self.shelf.borrow().chats.get(id).cloned().unwrap_or_default();
        let mut last = last.unwrap_or(Value::Null);
        if let Some(u) = chat.unsent.last()
            && u.at >= last["time"].as_i64().unwrap_or(0)
        {
            last = shown::unsent(u, own);
        }
        if last.is_null() && !whole {
            return None;
        }
        if let Value::Object(last) = &mut last {
            for big in ["parts", "marks", "reply", "reactions"] {
                last.remove(big);
            }
        }
        let group = thread.group().is_some();
        let (name, numbers, people, locked) = match &about {
            Some(Thread::Contact(c)) => {
                let number = c.phone_number.as_ref().map(|p| p.to_string());
                (c.title().unwrap_or_default(), number.into_iter().collect(), 0, false)
            }
            Some(Thread::Group(g)) => {
                let admin = g.members.iter().any(|m| m.id.account_id == own && matches!(m.role, Role::Administrator));
                (g.name.clone(), vec![], g.members.len(), g.announcement_only && !admin)
            }
            None => (String::new(), vec![], 0, false),
        };
        let own_chat = matches!(thread, ThreadId::Contact(c) if c == own);
        Some(json!({
            "id": id,
            "name": name,
            "numbers": numbers,
            "group": group,
            "kind": if group { "group" } else if own_chat { "self" } else { "person" },
            "people": people,
            "unread": chat.unread.len().max(usize::from(chat.marked)),
            "pinned": chat.pinned,
            "muted": chat.muted,
            "archived": chat.archived,
            "locked": locked,
            "photo": if own_chat || self.faceless.borrow().contains(id) { String::new() } else { self.face_name(id) },
            "typing": self.writing_in(id),
            "time": last["time"].as_i64().unwrap_or(0),
            "last": if last.is_null() { json!({}) } else { last },
        }))
    }

    /// Tells Messages about these chats, or about all of them.
    async fn tell(&self, ids: Option<Vec<String>>) {
        let ids = ids.unwrap_or_else(|| {
            let mut all: HashSet<String> = self.threads.borrow().keys().cloned().collect();
            all.extend(self.shelf.borrow().chats.keys().cloned());
            all.into_iter().collect()
        });
        let (mut chats, mut gone) = (Vec::new(), Vec::new());
        for id in ids {
            if let Some(chat) = self.describe(&id, false).await {
                self.listed.borrow_mut().insert(id);
                chats.push(chat);
            } else if self.listed.borrow_mut().remove(&id) {
                gone.push(id);
            }
        }
        self.shelf.borrow().save();
        if !chats.is_empty() || !gone.is_empty() {
            say(&json!({"type": "chats", "chats": chats, "gone": gone}));
        }
    }

    async fn tell_changes(self: Rc<Self>) {
        loop {
            self.soon.notified().await;
            tokio::time::sleep(Duration::from_millis(60)).await;
            let mut changed = std::mem::take(&mut *self.changed.borrow_mut());
            if self.stale.take() {
                // Signal says this once for each person in a group.
                tokio::time::sleep(Duration::from_millis(400)).await;
                self.stale.set(false);
                self.read_people().await;
                changed.extend(self.listed.borrow().iter().cloned());
            }
            if !changed.is_empty() {
                self.tell(Some(changed.into_iter().collect())).await;
            }
        }
    }

    async fn arrived(&self, m: ReceivedMessage) {
        let id = shown::chat_id(&m.thread);
        if let Some(here) = self.writing.borrow_mut().get_mut(&id) {
            here.remove(&m.id.sender);
        }
        match &m.content {
            ReceivedMessageContent::Main(_) => {
                let Some(rich) = m.as_rich_message() else { return };
                if !self.threads.borrow().contains_key(&id) || !self.names.borrow().contains_key(&m.id.sender) {
                    self.read_people().await;
                }
                let Some(message) = self.message(&rich) else { return };
                let when = m.id.timestamp.timestamp_millis();
                let out = Some(m.id.sender) == self.own();
                let quiet = {
                    let mut shelf = self.shelf.borrow_mut();
                    let chat = shelf.chat(&id);
                    // As on the phone, something new brings a chat back.
                    chat.archived = false;
                    chat.last = Some(chat.last.unwrap_or(0).max(when));
                    chat.first = if chat.first == 0 { when } else { chat.first.min(when) };
                    if out {
                        // Written on this PC or the phone: it was all seen.
                        chat.written = true;
                        chat.unsent.retain(|u| u.at != when);
                    } else if !chat.unread.contains(&(shown::person(&m.id.sender), when)) {
                        chat.unread.push((shown::person(&m.id.sender), when));
                    }
                    chat.muted
                };
                say(&json!({"type": "changed", "chat": id}));
                self.touch(&id);
                if out {
                    self.expiry.notify_one();
                } else {
                    say(&json!({"type": "received", "chat": id, "message": message, "quiet": quiet}));
                }
            }
            ReceivedMessageContent::Amendment(a) => {
                if let AmendmentMessageContent::Deletion(d) = a {
                    let gone = (shown::person(&d.deleted_message.sender), d.deleted_message.timestamp.timestamp_millis());
                    self.shelf.borrow_mut().chat(&id).unread.retain(|u| *u != gone);
                }
                say(&json!({"type": "changed", "chat": id}));
                self.touch(&id);
            }
            ReceivedMessageContent::Meta(MetaMessageContent::GroupChange(_) | MetaMessageContent::ContactChange(_)) => self.people_changed(),
            ReceivedMessageContent::Meta(_) => {}
        }
    }

    // The history from the phone

    fn told(&self, history: Value) {
        *self.history.borrow_mut() = history.clone();
        let mut state = self.state.borrow().clone();
        if state["state"] != "ready" {
            return;
        }
        if let (Value::Object(state), Value::Object(history)) = (&mut state, history) {
            state.remove("percent");
            state.extend(history);
        }
        self.say("ready", state);
    }

    async fn bring(self: Rc<Self>) {
        let mut wait = 5;
        let end = loop {
            let Some(offer) = self.shelf.borrow().offer.clone() else { break "" };
            let left = offer.since + if offer.place.is_empty() { PATIENCE } else { HOLD } - now();
            if left <= 0 {
                break "failed";
            }
            match Box::pin(self.fetch_history(offer)).await {
                Ok(()) => break "done",
                Err(Stop::Refused) => break "refused",
                Err(Stop::Failed(why)) => {
                    log::error!("the history did not come: {why}");
                    break "failed";
                }
                Err(Stop::NotYet) => wait = 1,
                Err(Stop::Later(why)) => log::warn!("the history has to wait: {why}"),
            }
            if self.state.borrow()["state"] == "signed-out" {
                break "";
            }
            tokio::time::sleep(Duration::from_secs(wait)).await;
            wait = (wait * 2).min(300);
        };
        {
            let mut shelf = self.shelf.borrow_mut();
            shelf.offer = None;
            shelf.save();
        }
        self.bringing.set(false);
        self.read_meanwhile.borrow_mut().clear();
        if !end.is_empty() {
            self.told(json!({"history": end}));
        }
    }

    async fn fetch_history(&self, offer: Offer) -> Result<(), Stop> {
        let (service, own_key) = self.service().await.ok_or(Stop::Later("no account"))?;
        let Offer { key, mut cdn, mut place, .. } = offer;
        if place.is_empty() {
            (cdn, place) = where_it_is(&service).await?;
            let mut shelf = self.shelf.borrow_mut();
            if let Some(offer) = &mut shelf.offer {
                (offer.cdn, offer.place) = (cdn, place.clone());
            }
            shelf.save();
        }
        self.told(json!({"history": "coming", "percent": 0}));
        let bytes = download(cdn, place).await.map_err(Stop::Later)?;
        let Some(AccountId(ServiceId::Aci(own))) = self.own() else { return Err(Stop::Later("no account")) };
        let bytes = tokio::task::spawn_blocking(move || history::unlock(bytes, &key, own)).await.map_err(|_| Stop::Failed("opening it"))?;
        self.take_in(bytes.map_err(why)?, Reader::new(own, own_key, now())).await
    }

    /// The account as Signal's web service knows it. presage has all of it
    /// and only hands it out as what it writes to disk.
    async fn service(&self) -> Option<(PushService, ProfileKey)> {
        use presage::store::StateStore;
        let account = self.store.presage_store().load_registration_data().await.ok()??;
        let password = serde_json::to_value(&account).ok()?["password"].as_str()?.to_owned();
        let credentials = ServiceCredentials {
            aci: Some(account.service_ids.aci),
            pni: Some(account.service_ids.pni),
            phonenumber: account.phone_number.to_string().parse().ok()?,
            password: Some(password),
            device_id: account.device_id.and_then(|d| d.try_into().ok()),
        };
        Some((PushService::new(SERVERS, Some(credentials), libsignal_service::USER_AGENT), account.profile_key()))
    }

    async fn take_in(&self, bytes: Vec<u8>, mut reader: Reader) -> Result<(), Stop> {
        // Reading is quick and the database is not, so it waits for it.
        let (sender, mut brought) = mpsc::channel(256);
        let reading = tokio::task::spawn_blocking(move || history::read(&bytes, &mut reader, |b, done| sender.blocking_send((b, done)).is_ok()));
        let (mut chats, mut added): (Vec<history::Chat>, HashMap<String, Added>) = Default::default();
        let (mut ends, mut stays, mut strangers) = (HashMap::new(), HashSet::new(), HashSet::new());
        let recent = now() - 60 * DAY;
        let mut before = 0;
        while let Some((what, done)) = brought.recv().await {
            if done != before {
                before = done;
                self.told(json!({"history": "coming", "percent": done}));
            }
            match what {
                Brought::Chat(c) => chats.push(c),
                Brought::Message(m) => {
                    self.keep(&m.thread, m.rows).await?;
                    let a = added.entry(m.chat.clone()).or_default();
                    a.last = a.last.max(m.when);
                    a.first = if a.first == 0 { m.when } else { a.first.min(m.when) };
                    a.written |= m.out;
                    if m.unread {
                        a.unread.push((m.sender, m.when));
                    }
                    if let Some(end) = m.ends {
                        ends.insert(m.id, (m.chat, end));
                    } else if m.stays && m.when > recent {
                        stays.insert(m.id);
                    }
                }
                Brought::Rows(thread, rows) => self.keep(&thread, rows).await?,
                Brought::Person(c, known) => {
                    if !known {
                        strangers.insert(format!("c:{}", c.uuid));
                    }
                    self.keep_person(*c).await?;
                }
                Brought::Group(key, group) => self.keep_group(key, *group).await?,
            }
        }
        reading.await.map_err(|_| Stop::Failed("reading it"))?.map_err(why)?;

        {
            let mut shelf = self.shelf.borrow_mut();
            for c in chats {
                let Some(a) = added.remove(&c.id) else { continue };
                let chat = shelf.chat(&c.id);
                chat.first = if chat.first == 0 { a.first } else { chat.first.min(a.first) };
                chat.last = Some(chat.last.unwrap_or(0).max(a.last));
                chat.written |= a.written;
                chat.pinned |= c.pinned;
                chat.muted |= c.muted;
                chat.marked |= c.marked;
                chat.archived |= c.archived;
                for u in a.unread {
                    if !chat.unread.contains(&u) {
                        chat.unread.push(u);
                    }
                }
                chat.unread.sort_by_key(|u| u.1);
            }
            shelf.ends.extend(ends);
            shelf.stays.extend(stays);
            shelf.strangers.extend(strangers);
            shelf.read_elsewhere(&self.read_meanwhile.borrow());
            shelf.save();
        }
        // The store keeps a list of groups by itself, made when it opened.
        if let Some(group) = self.store.groups().await.ok().and_then(|g| g.into_iter().next()) {
            let _ = self.store.upsert_group(group).await;
        }
        self.faceless.borrow_mut().clear();
        self.read_people().await;
        self.tell(None).await;
        for id in self.listed.borrow().iter() {
            say(&json!({"type": "changed", "chat": id}));
        }
        self.expiry.notify_one();
        Ok(())
    }

    async fn keep(&self, thread: &presage::store::Thread, rows: Vec<libsignal_service::content::Content>) -> Result<(), Stop> {
        use presage::store::ContentsStore;
        let store = self.store.presage_store();
        for row in rows {
            store.save_message(thread, row).await.map_err(|_| Stop::Later("the database"))?;
        }
        Ok(())
    }

    /// Somebody the phone told us about already keeps what it said, but for
    /// a name it left out.
    async fn keep_person(&self, mut person: presage::model::contacts::Contact) -> Result<(), Stop> {
        use presage::store::ContentsStore;
        let mut store = self.store.presage_store();
        self.keep_key(person.uuid, &person.profile_key).await;
        let who = ServiceId::Aci(person.uuid.into());
        if let Ok(Some(there)) = store.contact_by_id(&who).await {
            if !there.name.is_empty() || person.name.is_empty() {
                return Ok(());
            }
            person = presage::model::contacts::Contact { name: person.name, ..there };
        }
        store.save_contact(&person).await.map_err(|_| Stop::Later("the database"))
    }

    /// Without someone's key their picture cannot be asked for. The phone's
    /// list of contacts has none, and saving it empties the ones kept with
    /// them, so they are kept apart. Says whether it was news.
    async fn keep_key(&self, who: uuid::Uuid, key: &[u8]) -> bool {
        use presage::store::ContentsStore;
        let Ok(key) = <[u8; 32]>::try_from(key).map(ProfileKey::create) else { return false };
        let mut store = self.store.presage_store();
        let known = store.profile_key(&ServiceId::Aci(who.into())).await.ok().flatten();
        if known.is_some_and(|k| k.get_bytes() == key.get_bytes()) {
            return false;
        }
        store.upsert_profile_key(&who, key).await.is_ok()
    }

    /// Everyone's key, from the contacts Signal keeps for all of the
    /// account's devices.
    async fn fetch_keys(&self) {
        use libsignal_service::master_key::StorageServiceKey;
        use presage::proto::{manifest_record::identifier::Type, storage_record::Record};
        use presage::store::StateStore;
        let Ok(Some(master)) = self.store.presage_store().fetch_master_key().await else { return };
        let Some((service, _)) = self.service().await else { return };
        let storage = match libsignal_service::StorageService::new(service, StorageServiceKey::from_master_key(&master)).await {
            Ok(storage) => storage,
            Err(e) => return log::warn!("the contacts' keys did not come: {e}"),
        };
        let manifest = match storage.manifest().await {
            Ok(manifest) => manifest,
            Err(e) => return log::warn!("the contacts' keys did not come: {e}"),
        };
        let people: Vec<Vec<u8>> = manifest.identifiers.iter().filter(|i| i.r#type() == Type::Contact).map(|i| i.raw.clone()).collect();
        let mut news = 0;
        for some in people.chunks(100) {
            let records = match storage.read_items(some.to_vec(), Some(&manifest.record_ikm)).await {
                Ok(records) => records,
                Err(e) => {
                    log::warn!("some of the contacts' keys did not come: {e}");
                    continue;
                }
            };
            for record in records {
                let Some(Record::Contact(c)) = record.record else { continue };
                if let Some(who) = whose(&c) {
                    news += usize::from(self.keep_key(who, &c.profile_key).await);
                }
            }
        }
        log::info!("{news} new keys of {} contacts", people.len());
        if news > 0 {
            self.faceless.borrow_mut().clear();
            self.people_changed();
        }
    }

    async fn keep_group(&self, key: [u8; 32], group: presage::model::groups::Group) -> Result<(), Stop> {
        use presage::store::ContentsStore;
        let store = self.store.presage_store();
        if let Ok(Some(there)) = store.group(key).await
            && there.revision >= group.revision
        {
            return Ok(());
        }
        store.save_group(key, group).await.map_err(|_| Stop::Later("the database"))
    }

    // What Messages asks for

    async fn history(&self, id: &str, count: usize) -> Option<Value> {
        let thread = shown::thread_of(id)?;
        let own = self.own()?;
        let mut thread_json = self.describe(id, true).await?;
        let chat = self.shelf.borrow().chats.get(id).cloned().unwrap_or_default();
        // Further back each time, rather than all of it to show the end.
        let mut span = 3 * DAY;
        let (mut messages, more) = loop {
            let from = (chat.last.unwrap_or(0) - span).max(0);
            let some: Vec<Value> = self.between(thread, from).await.iter().filter_map(|m| self.message(m)).collect();
            let all = from <= chat.first;
            if some.len() >= count || all {
                break (some, !all);
            }
            span *= 4;
        };
        let here: HashSet<String> = messages.iter().filter_map(|m| m["id"].as_str().map(str::to_owned)).collect();
        messages.extend(chat.unsent.iter().map(|u| shown::unsent(u, own)).filter(|u| !here.contains(u["id"].as_str().unwrap_or(""))));
        messages.sort_by_key(|m| m["time"].as_i64());
        let extra = messages.len().saturating_sub(count);
        thread_json["more"] = json!(more || extra > 0);
        let mut messages = messages.split_off(extra);
        let again = self.again.borrow();
        for m in &mut messages {
            let Some(how) = m["id"].as_str().and_then(|m| again.get(&(id.to_owned(), m.to_owned()))) else { continue };
            let how = match how {
                Again::Failed => "failed",
                Again::Lost => "lost",
                _ => "asked",
            };
            for part in m["parts"].as_array_mut().into_iter().flatten().filter(|p| p["gone"] == true) {
                part["again"] = json!(how);
            }
        }
        thread_json["messages"] = json!(messages);
        Some(thread_json)
    }

    /// One message as it came, without what was done to it later.
    async fn stored(&self, id: &str, wanted: &MessageId) -> Option<MainMessageContent> {
        use presage::store::ContentsStore;
        let thread = self.kept_as(shown::thread_of(id)?, id)?;
        let row = self.store.presage_store().message(&thread, wanted.timestamp.timestamp_millis() as u64).await.ok()??;
        let read: Vec<ReceivedMessage> = ftypes::convert::from_presage::message(row, self.store.clone()).await.ok()?.into();
        read.into_iter().filter(|m| m.id == *wanted).find_map(|m| Some(m.as_rich_message()?.content.inner))
    }

    fn kept_as(&self, thread: ThreadId, id: &str) -> Option<presage::store::Thread> {
        use presage::store::Thread as Stored;
        match (thread, self.threads.borrow().get(id)) {
            (ThreadId::Contact(who), _) => Some(Stored::Contact(who.0)),
            (_, Some(Thread::Group(g))) => Some(Stored::Group(g.secrets.master_key)),
            _ => None,
        }
    }

    async fn file(self: &Rc<Self>, id: &str, message: &str, part: &str) -> Option<String> {
        if let Some(who) = part.strip_prefix("face:") {
            return self.face(who.split('?').next().unwrap_or(who)).await;
        }
        let wanted = shown::message_of(message)?;
        if let Some(n) = part.strip_prefix("unsent-") {
            let shelf = self.shelf.borrow();
            let u = shelf.chats.get(id)?.unsent.iter().find(|u| u.at == wanted.timestamp.timestamp_millis())?;
            return u.files.get(n.parse::<usize>().ok()?).cloned();
        }
        let n: usize = part.parse().ok()?;
        let MainMessageContent::Text(text) = self.stored(id, &wanted).await? else { return None };
        let attachment = text.attachments.into_iter().nth(n)?;
        let about = attachment.properties().clone();
        let mime = about.content_type.unwrap_or_default();
        // Each in a folder of its own, so that it can keep its name. The name
        // is the sender's, so only its last part counts.
        let folder = self.files.join(format!("{}-{n}", message.replace('/', "-")));
        let name = about.file_name.map(|f| shown::file_name(&f)).filter(|f| !f.is_empty()).unwrap_or_else(|| format!("signal{}", shown::ending(&mime)));
        let path = folder.join(name);
        if !path.exists() {
            let bytes = match attachment {
                AttachmentOrPointer::Attachment(a) => a.content,
                AttachmentOrPointer::Pointer(p) if matches!(p.id, AttachmentIdentifier::CdnId(0)) => return None,
                AttachmentOrPointer::Pointer(p) if p.secrets.digest.as_ref().is_some_and(|d| d.starts_with(history::PLAIN)) => match Box::pin(fetch(p)).await {
                    Ok(bytes) => bytes,
                    Err(why) => {
                        log::warn!("a file from the history did not come: {why}");
                        if why == NOT_THERE {
                            self.gone(id, message, n).await;
                        }
                        return None;
                    }
                },
                AttachmentOrPointer::Pointer(p) => match self.handle()?.attachment(p).await {
                    Ok(bytes) => bytes,
                    Err(e) => {
                        log::warn!("a file did not come: {}", source_of(&e));
                        if source_of(&e).contains(NOT_THERE) {
                            self.gone(id, message, n).await;
                        }
                        return None;
                    }
                },
            };
            self.make_room(bytes.len() as u64);
            std::fs::create_dir_all(&folder).ok()?;
            let part = folder.join(".part");
            std::fs::write(&part, bytes).ok()?;
            std::fs::rename(&part, &path).ok()?;
        }
        Some(path.to_string_lossy().into_owned())
    }

    // Files that Signal no longer has, from the phone

    /// The files of a stored message, changed and kept.
    async fn change_files(&self, thread: ThreadId, when: i64, change: impl FnOnce(&mut Vec<&mut AttachmentPointer>)) -> bool {
        use libsignal_service::content::{ContentBody, sync_message::Content as Sync};
        use presage::store::ContentsStore;
        let id = shown::chat_id(&thread);
        let Some(stored) = self.kept_as(thread, &id) else { return false };
        let store = self.store.presage_store();
        let Ok(Some(mut row)) = store.message(&stored, when as u64).await else { return false };
        let data = match &mut row.body {
            ContentBody::DataMessage(data) => Some(data),
            ContentBody::SynchronizeMessage(sync) => match &mut sync.content {
                Some(Sync::Sent(sent)) => sent.message.as_mut(),
                _ => None,
            },
            _ => None,
        };
        let Some(data) = data else { return false };
        let sticker = data.sticker.as_mut().and_then(|s| s.data.as_mut());
        change(&mut data.attachments.iter_mut().chain(sticker).collect());
        store.save_message(&stored, row).await.is_ok()
    }

    /// Signal has let go of a file sooner than it said.
    async fn gone(&self, id: &str, message: &str, n: usize) {
        let (Some(thread), Some(wanted)) = (shown::thread_of(id), shown::message_of(message)) else { return };
        let changed = self.change_files(thread, wanted.timestamp.timestamp_millis(), |files| {
            if let Some(file) = files.get_mut(n) {
                file.attachment_identifier = Some(AttachmentIdentifier::CdnId(0));
            }
        });
        if changed.await {
            say(&json!({"type": "changed", "chat": id}));
        }
    }

    fn fetch_again(self: Rc<Self>, chat: String, message: String) {
        let one = (chat, message);
        if shown::message_of(&one.1).is_none() || !matches!(self.again.borrow().get(&one), None | Some(Again::Failed)) {
            return;
        }
        self.now_again(&one, Some(Again::Queued));
        self.queue.borrow_mut().push(one);
        self.ask_next();
    }

    fn now_again(&self, one: &(String, String), how: Option<Again>) {
        match how {
            Some(how) => self.again.borrow_mut().insert(one.clone(), how),
            None => self.again.borrow_mut().remove(one),
        };
        say(&json!({"type": "changed", "chat": one.0}));
    }

    fn ask_next(self: Rc<Self>) {
        while self.again.borrow().values().filter(|a| matches!(a, Again::Asked(_) | Again::Coming(_))).count() < AT_ONCE {
            let Some(one) = self.queue.borrow_mut().pop() else { return };
            self.again.borrow_mut().insert(one.clone(), Again::Asked(std::time::Instant::now()));
            tokio::task::spawn_local(self.clone().ask_for(one));
        }
    }

    async fn ask_for(self: Rc<Self>, one: (String, String)) {
        let sent = match (self.handle(), request_for(&one.0, &one.1)) {
            (Some(handle), Some(request)) => handle.send_sync(request).await.map_err(|e| log::warn!("the phone was not asked: {}", source_of(&e))).is_ok(),
            _ => false,
        };
        while sent {
            tokio::time::sleep(Duration::from_secs(2)).await;
            match self.again.borrow().get(&one) {
                Some(Again::Asked(since)) if since.elapsed() < SILENCE => {}
                Some(Again::Coming(since)) if since.elapsed() < UPLOAD => {}
                Some(Again::Asked(_) | Again::Coming(_)) => break,
                _ => return,
            }
        }
        self.now_again(&one, Some(Again::Failed));
        self.ask_next();
    }

    async fn came_again(self: Rc<Self>, files: Files) {
        let Some((thread, id, message)) = about(&files) else { return };
        let one = (id, message);
        let how = match files.data {
            Some(FilesData::Attachments(list)) => {
                let (mut coming, mut lost) = (false, false);
                let (mut away, mut came) = (0, 0);
                let when = shown::message_of(&one.1).map_or(0, |m| m.timestamp.timestamp_millis());
                let kept = self.change_files(thread, when, |here| {
                    away = here.iter().filter(|f| f.attachment_identifier == Some(AttachmentIdentifier::CdnId(0))).count();
                    for (file, new) in here.iter_mut().zip(list.attachments) {
                        if file.attachment_identifier != Some(AttachmentIdentifier::CdnId(0)) {
                            continue;
                        }
                        match new.data {
                            Some(FileData::Attachment(new)) if !matches!(new.attachment_identifier, None | Some(AttachmentIdentifier::CdnId(0))) => {
                                came += 1;
                                **file = AttachmentPointer {
                                    flags: new.flags.or(file.flags),
                                    width: new.width.or(file.width),
                                    height: new.height.or(file.height),
                                    file_name: new.file_name.clone().or(file.file_name.take()),
                                    content_type: new.content_type.clone().or(file.content_type.take()),
                                    ..new
                                };
                            }
                            // 0 is that it is on its way.
                            Some(FileData::Status(0)) => coming = true,
                            _ => lost = true,
                        }
                    }
                });
                match (kept.await, coming, lost) {
                    (false, ..) | (_, false, true) => Some(Again::Lost),
                    (_, true, _) => Some(Again::Coming(std::time::Instant::now())),
                    // An answer that says nothing about some of them.
                    _ if came < away => Some(Again::Lost),
                    _ => None,
                }
            }
            _ => Some(Again::Lost),
        };
        self.now_again(&one, how);
        self.ask_next();
    }

    fn make_room(&self, wanted: u64) {
        let Ok(folders) = std::fs::read_dir(&self.files) else { return };
        let mut kept: Vec<_> = folders
            .flatten()
            .filter_map(|f| {
                let size: u64 = std::fs::read_dir(f.path()).ok()?.flatten().filter_map(|e| e.metadata().ok()).map(|m| m.len()).sum();
                Some((f.metadata().ok()?.modified().ok()?, size, f.path()))
            })
            .collect();
        kept.sort();
        let mut total: u64 = kept.iter().map(|k| k.1).sum::<u64>() + wanted;
        for (_, size, path) in kept {
            if total <= KEPT {
                break;
            }
            total -= size;
            let _ = std::fs::remove_dir_all(path);
        }
    }

    async fn send(&self, id: &str, when: i64) {
        let Some(thread) = shown::thread_of(id) else { return };
        let Some(unsent) = self.shelf.borrow().chats.get(id).and_then(|c| c.unsent.iter().find(|u| u.at == when).cloned()) else { return };
        let mut attachments = Vec::new();
        let mut error = "";
        for path in &unsent.files {
            match std::fs::read(path) {
                Ok(content) => attachments.push(AttachmentOrPointer::Attachment(Attachment {
                    properties: AttachmentProperties {
                        content_type: Some(shown::mime(path).to_owned()),
                        size: Some(content.len() as u32),
                        file_name: Some(shown::file_name(path)).filter(|_| unsent.voice == 0),
                        width: None,
                        height: None,
                        caption: None,
                        blur_hash: None,
                        uploaded: None,
                        thumbnail: None,
                    },
                    content,
                })),
                Err(_) => error = "file",
            }
        }
        let quote = match self.find(id, &unsent.reply).await {
            Some(m) if !unsent.reply.is_empty() => {
                let words = self.message(&m).and_then(|m| m["text"].as_str().map(str::to_owned)).unwrap_or_default();
                Some(Quote { quoted_message: m.id, body: Some(words), attachments: vec![], body_ranges: vec![], kind: QuoteKind::Normal })
            }
            _ => None,
        };
        if error.is_empty() {
            let text = TextMessage {
                body: Some(unsent.text.clone()).filter(|t| !t.is_empty()),
                attachments,
                quote,
                body_ranges: vec![],
                previews: vec![],
                contacts: vec![],
                is_view_once: false,
            };
            let content = ReceivedMessageContent::Main(MainMessageContent::Text(text));
            match self.handle() {
                Some(handle) => {
                    if let Err(e) = handle.send_answered(thread, content, at(when)).await {
                        log::warn!("not sent: {}", source_of(&e));
                        self.wrong(&e);
                        error = error_name(&e);
                    }
                }
                None => error = "offline",
            }
        }
        {
            let mut shelf = self.shelf.borrow_mut();
            let chat = shelf.chat(id);
            if error.is_empty() {
                chat.unsent.retain(|u| u.at != when);
            } else if let Some(u) = chat.unsent.iter_mut().find(|u| u.at == when) {
                error.clone_into(&mut u.error);
            }
            shelf.save();
        }
        say(&json!({"type": "changed", "chat": id}));
        self.touch(id);
        if !error.is_empty()
            && let Some(own) = self.own()
        {
            say(&json!({"type": "failed", "chat": id, "message": shown::unsent(&Unsent { error: error.into(), ..unsent }, own)}));
        }
    }

    async fn read(&self, id: &str, on: bool) {
        let (unread, tell_them) = {
            let mut shelf = self.shelf.borrow_mut();
            let receipts = shelf.read_receipts;
            let chat = shelf.chat(id);
            if on == (chat.unread.is_empty() && !chat.marked) {
                return;
            }
            chat.marked = !on;
            let known = chat.written || id.starts_with("g:");
            (if on { std::mem::take(&mut chat.unread) } else { Vec::new() }, receipts && known)
        };
        self.saw(unread.iter().map(|(who, when)| format!("{who}/{when}")));
        self.shelf.borrow().save();
        self.touch(id);
        self.expiry.notify_one();
        let Some(handle) = self.handle() else { return };
        let ids: Vec<MessageId> = unread.iter().filter_map(|(who, when)| shown::message_of(&format!("{who}/{when}"))).collect();
        if ids.is_empty() {
            return;
        }
        // The phone and the account's other devices, always.
        handle.sync_read(ids.iter().map(|m| (m.sender, m.timestamp.timestamp_millis())).collect()).await;
        if tell_them {
            let mut by_sender: HashMap<AccountId, Vec<MessageId>> = HashMap::new();
            for m in ids {
                by_sender.entry(m.sender).or_default().push(m);
            }
            for (sender, message_ids) in by_sender {
                let receipt = ReceiptMessage { message_ids, kind: ReceiptKind::Read };
                let content = ReceivedMessageContent::Amendment(AmendmentMessageContent::Receipt(receipt));
                if let Err(e) = handle.send_answered(ThreadId::Contact(sender), content, Utc::now()).await {
                    log::warn!("a read mark was not sent: {}", source_of(&e));
                }
            }
        }
    }

    async fn delete(&self, id: &str, message: &str) {
        let (Some(thread), Some(m)) = (shown::thread_of(id), shown::message_of(message)) else { return };
        let when = m.timestamp.timestamp_millis();
        self.delete_here(id, thread, &m).await;
        self.shelf.borrow_mut().chat(id).unsent.retain(|u| u.at != when);
        say(&json!({"type": "changed", "chat": id}));
        self.touch(id);
    }

    async fn delete_here(&self, id: &str, thread: ThreadId, m: &MessageId) {
        use presage::store::ContentsStore;
        let when = m.timestamp.timestamp_millis();
        let Some(stored) = self.kept_as(thread, id) else { return };
        if let Err(e) = self.store.presage_store().delete_message(&stored, when as u64).await {
            log::warn!("a message was not deleted: {e}");
        }
        let mut shelf = self.shelf.borrow_mut();
        let message = shown::message_id(m);
        shelf.seen.remove(&message);
        shelf.ends.remove(&message);
        shelf.stays.remove(&message);
        let who = shown::person(&m.sender);
        let chat = shelf.chat(id);
        chat.unread.retain(|u| *u != (who.clone(), when));
        if chat.last == Some(when) || chat.first == when {
            // Looked for again the next time it is wanted.
            chat.last = None;
        }
    }

    async fn search(&self, words: &str) -> Vec<Value> {
        let words = words.to_lowercase();
        let chats: Vec<String> = self.listed.borrow().iter().cloned().collect();
        let mut found = Vec::new();
        for id in chats {
            let Some(thread) = shown::thread_of(&id) else { continue };
            let (name, group) = match self.threads.borrow().get(&id) {
                Some(t) => (t.title().unwrap_or_default(), t.is_group()),
                None => continue,
            };
            for m in self.between(thread, 0).await {
                let Some(mut m) = self.message(&m) else { continue };
                if m["text"].as_str().unwrap_or("").to_lowercase().contains(&words)
                    && let Value::Object(hit) = &mut m
                {
                    hit.remove("parts");
                    hit.extend([("chat".into(), json!(id)), ("name".into(), json!(name)), ("group".into(), json!(group))]);
                    found.push(m);
                }
            }
        }
        found.sort_by_key(|m| std::cmp::Reverse(m["time"].as_i64()));
        found.truncate(100);
        found
    }

    fn people(&self) -> Vec<Value> {
        let own = self.own();
        let (shelf, listed) = (self.shelf.borrow(), self.listed.borrow());
        let mut people: Vec<Value> = self
            .contacts
            .borrow()
            .iter()
            .filter(|c| !c.is_blocked && Some(c.id.account_id) != own)
            .filter(|c| {
                let id = shown::chat_id(&ThreadId::Contact(c.id.account_id));
                !shelf.strangers.contains(&id) || listed.contains(&id)
            })
            .filter_map(|c| {
                let number = c.phone_number.as_ref().map(|p| p.to_string()).unwrap_or_default();
                Some(json!({"id": shown::chat_id(&ThreadId::Contact(c.id.account_id)), "name": c.title()?, "number": number}))
            })
            .collect();
        people.extend(self.threads.borrow().iter().filter_map(|(id, t)| match t {
            Thread::Group(g) => Some(json!({"id": id, "name": g.name, "number": ""})),
            Thread::Contact(_) => None,
        }));
        people
    }

    // Messages that disappear

    fn timer(&self, id: &str) -> i64 {
        match self.threads.borrow().get(id).map(Thread::disappearing_messages_timer) {
            Some(Timer::On(d)) => d.num_milliseconds(),
            _ => 0,
        }
    }

    /// The time these have starts now.
    fn saw(&self, ids: impl Iterator<Item = String>) {
        let mut shelf = self.shelf.borrow_mut();
        for id in ids {
            shelf.seen.entry(id).or_insert_with(now);
        }
        // The longest Signal allows is four weeks.
        let oldest = now() - 60 * DAY;
        shelf.seen.retain(|_, when| *when > oldest);
        shelf.stays.retain(|id| shown::message_of(id).is_some_and(|m| m.timestamp.timestamp_millis() > oldest));
    }

    async fn expire(self: Rc<Self>) {
        let mut wait = Duration::from_secs(3600);
        loop {
            tokio::select! {
                () = self.expiry.notified() => {}
                () = tokio::time::sleep(wait) => {}
            }
            let mut next = 3_600_000;
            let over: Vec<(String, String)> = {
                let shelf = self.shelf.borrow();
                let left = |end: i64| end - now();
                next = shelf.ends.values().map(|(_, end)| left(*end)).filter(|l| *l > 0).fold(next, i64::min);
                shelf.ends.iter().filter(|(_, (_, end))| left(*end) <= 0).map(|(id, (chat, _))| (id.clone(), chat.clone())).collect()
            };
            for (message, id) in over {
                if let (Some(thread), Some(m)) = (shown::thread_of(&id), shown::message_of(&message)) {
                    self.delete_here(&id, thread, &m).await;
                    say(&json!({"type": "changed", "chat": id}));
                    self.touch(&id);
                }
                self.shelf.borrow_mut().ends.remove(&message);
            }
            let ids: Vec<String> = self.listed.borrow().iter().cloned().collect();
            for id in ids {
                let timer = self.timer(&id);
                let (Some(thread), Some(own), true) = (shown::thread_of(&id), self.own(), timer > 0) else { continue };
                let mut gone = false;
                for m in self.between(thread, now() - 60 * DAY).await {
                    let known = {
                        let (shelf, message) = (self.shelf.borrow(), shown::message_id(&m.id));
                        shelf.stays.contains(&message) || shelf.ends.contains_key(&message)
                    };
                    if known {
                        continue;
                    }
                    let start = if m.id.sender == own {
                        Some(m.id.timestamp.timestamp_millis())
                    } else {
                        self.shelf.borrow().seen.get(&shown::message_id(&m.id)).copied()
                    };
                    let Some(start) = start else { continue };
                    let left = start + timer - now();
                    if left <= 0 {
                        self.delete_here(&id, thread, &m.id).await;
                        gone = true;
                    } else {
                        next = next.min(left);
                    }
                }
                if gone {
                    say(&json!({"type": "changed", "chat": id}));
                    self.touch(&id);
                }
            }
            wait = Duration::from_millis(next.max(1000) as u64);
        }
    }

    async fn asked(self: Rc<Self>, request: Value) {
        let text = |k: &str| request.get(k).and_then(Value::as_str).unwrap_or("").to_owned();
        let on = request.get("on").and_then(Value::as_bool).unwrap_or(false);
        let chat = text("chat");
        let reply = |mut answer: Value| {
            answer["type"] = json!("reply");
            answer["n"] = request["n"].clone();
            say(&answer);
        };
        match text("op").as_str() {
            "history" => {
                let count = request["count"].as_u64().unwrap_or(50).max(1) as usize;
                let thread = self.history(&chat, count).await;
                reply(thread.map_or_else(|| json!({}), |t| json!({"thread": t})));
            }
            "file" => {
                let path = self.file(&chat, &text("message"), &text("part")).await;
                reply(json!({"path": path.unwrap_or_default()}));
            }
            "send" => {
                let files: Vec<String> = request["files"].as_array().into_iter().flatten().filter_map(|f| f.as_str().map(str::to_owned)).collect();
                let words = text("text").trim().to_owned();
                if (words.is_empty() && files.is_empty()) || shown::thread_of(&chat).is_none() || self.own().is_none() {
                    return;
                }
                let when = {
                    let mut shelf = self.shelf.borrow_mut();
                    let c = shelf.chat(&chat);
                    let when = now().max(c.unsent.last().map_or(0, |u| u.at + 1));
                    c.unsent.push(Unsent { at: when, text: words, files, reply: text("reply"), voice: request["voice"].as_u64().unwrap_or(0), error: String::new() });
                    shelf.save();
                    when
                };
                say(&json!({"type": "changed", "chat": chat}));
                self.touch(&chat);
                self.send(&chat, when).await;
            }
            "retry" => {
                let Some(when) = shown::message_of(&text("message")).map(|m| m.timestamp.timestamp_millis()) else { return };
                let mut again = false;
                if let Some(u) = self.shelf.borrow_mut().chat(&chat).unsent.iter_mut().find(|u| u.at == when) {
                    again = !u.error.is_empty();
                    u.error.clear();
                }
                if again {
                    say(&json!({"type": "changed", "chat": chat}));
                    self.touch(&chat);
                    self.send(&chat, when).await;
                }
            }
            "read" => self.read(&chat, on).await,
            "pin" => {
                self.shelf.borrow_mut().chat(&chat).pinned = on;
                self.touch(&chat);
            }
            "archive" => {
                self.shelf.borrow_mut().chat(&chat).archived = on;
                self.touch(&chat);
            }
            "again" => self.fetch_again(chat, text("message")),
            "mute" => {
                self.shelf.borrow_mut().chat(&chat).muted = on;
                self.touch(&chat);
            }
            "delete" if request["everyone"] == true => {
                if let Some(m) = self.find(&chat, &text("message")).await.filter(|m| Some(m.id.sender) == self.own()) {
                    self.amend(&chat, AmendmentMessageContent::Deletion(DeletionMessage { deleted_message: m.id }), "delete").await;
                }
            }
            "delete" => self.delete(&chat, &text("message")).await,
            "can" => reply(self.can(&chat, &text("message")).await),
            "typing" => self.typing(&chat, on).await,
            "react" => {
                if let Some(m) = self.find(&chat, &text("message")).await {
                    let operation = if on { ReactionOperation::Add } else { ReactionOperation::Remove };
                    let reaction = ReactionMessage { reaction_to_message: m.id, emoji: text("emoji"), operation };
                    self.amend(&chat, AmendmentMessageContent::Reaction(reaction), "reaction").await;
                }
            }
            "edit" => {
                let words = text("text").trim().to_owned();
                if let Some(m) = self.find(&chat, &text("message")).await
                    && let MainMessageContent::Text(mut updated) = m.content.inner
                    && !words.is_empty()
                {
                    updated.body = Some(words);
                    updated.body_ranges.clear();
                    self.amend(&chat, AmendmentMessageContent::EditMessage(EditMessage { edited_message: m.id, updated }), "edit").await;
                }
            }
            "search" => {
                let found = self.search(&text("words")).await;
                reply(json!({"found": found}));
            }
            "contacts" => reply(json!({"people": self.people()})),
            "write-to" => {
                let person = text("person");
                let known = self.threads.borrow().contains_key(&person);
                let chat = if known { self.describe(&person, true).await } else { None };
                reply(json!({"chat": chat.unwrap_or_else(|| json!({}))}));
            }
            "sign-out" => {
                if let Some(handle) = self.handle() {
                    match tokio::time::timeout(Duration::from_secs(5), handle.unlink_self()).await {
                        Ok(Ok(())) => {}
                        Ok(Err(e)) => log::warn!("Signal was not told: {}", source_of(&e)),
                        Err(_) => log::warn!("Signal was not told: no answer"),
                    }
                }
                let _ = std::fs::remove_dir_all(&self.files);
                self.say("signed-out", json!({}));
            }
            _ => {}
        }
    }
}

/// Asks the phone to put a message's files on Signal's servers again.
fn request_for(chat: &str, message: &str) -> Option<SyncMessage> {
    use presage::proto::{AddressableMessage, ConversationIdentifier, addressable_message::Author, conversation_identifier::Identifier};
    let message = shown::message_of(message)?;
    let identifier = match shown::thread_of(chat)? {
        ThreadId::Contact(who) => Identifier::ThreadServiceIdBinary(who.0.service_id_binary().into()),
        ThreadId::Group(group) => Identifier::ThreadGroupId(group.0.to_vec().into()),
    };
    let request = sync_message::AttachmentBackfillRequest {
        target_message: Some(AddressableMessage {
            author: Some(Author::AuthorServiceIdBinary(message.sender.0.service_id_binary().into())),
            sent_timestamp: Some(message.timestamp.timestamp_millis() as u64),
        }),
        target_conversation: Some(ConversationIdentifier { identifier: Some(identifier) }),
    };
    Some(SyncMessage { content: Some(sync_message::Content::AttachmentBackfillRequest(request)), ..Default::default() })
}

/// Which message an answer to that is about.
fn about(files: &Files) -> Option<(ThreadId, String, String)> {
    use presage::proto::{addressable_message::Author, conversation_identifier::Identifier};
    let target = files.target_message.as_ref()?;
    let sender = AccountId(match target.author.as_ref()? {
        Author::AuthorServiceIdBinary(who) => ServiceId::parse_from_service_id_binary(who)?,
        Author::AuthorServiceId(who) => ServiceId::parse_from_service_id_string(who)?,
        Author::AuthorE164(_) => return None,
    });
    let thread = match files.target_conversation.as_ref()?.identifier.as_ref()? {
        Identifier::ThreadServiceIdBinary(who) => ThreadId::Contact(AccountId(ServiceId::parse_from_service_id_binary(who)?)),
        Identifier::ThreadServiceId(who) => ThreadId::Contact(AccountId(ServiceId::parse_from_service_id_string(who)?)),
        Identifier::ThreadGroupId(group) => ThreadId::Group(ftypes::GroupId(group[..].try_into().ok()?)),
        Identifier::ThreadE164(_) => return None,
    };
    let timestamp = DateTime::from_timestamp_millis(target.sent_timestamp?.try_into().ok()?)?;
    let message = shown::message_id(&MessageId { sender, timestamp, sub_id: ftypes::MessageSubId::Primary });
    let id = shown::chat_id(&thread);
    Some((thread, id, message))
}

fn why(unreadable: Unreadable) -> Stop {
    Stop::Failed(match unreadable {
        Unreadable::Locked => "it does not open with the phone's key",
        Unreadable::Cut => "it is not whole",
    })
}

/// Asks where the phone put the history, for as long as Signal holds the
/// line each time.
async fn where_it_is(service: &PushService) -> Result<(u32, String), Stop> {
    let request = service
        .request(Method::GET, Endpoint::service("v1/devices/transfer_archive?timeout=50"), HttpAuthOverride::NoOverride)
        .map_err(|_| Stop::Failed("the request"))?;
    let answer = request.send().await.map_err(|_| Stop::Later("no connection"))?;
    match answer.status().as_u16() {
        200 => {}
        204 => return Err(Stop::NotYet),
        401 | 403 => return Err(Stop::Refused),
        _ => return Err(Stop::Later("Signal did not say")),
    }
    let answer: Value = answer.bytes().await.ok().and_then(|b| serde_json::from_slice(&b).ok()).unwrap_or_default();
    if !answer["error"].is_null() {
        return Err(Stop::Refused);
    }
    match (answer["cdn"].as_u64().and_then(|c| c.try_into().ok()), answer["key"].as_str()) {
        (Some(cdn), Some(key)) => Ok((cdn, key.to_owned())),
        _ => Err(Stop::Later("an answer without a place")),
    }
}

async fn download(cdn: u32, place: String) -> Result<Vec<u8>, &'static str> {
    let from = presage::proto::AttachmentPointer { cdn_number: Some(cdn), attachment_identifier: Some(AttachmentIdentifier::CdnKey(place)), ..Default::default() };
    let mut service = PushService::new(SERVERS, None, libsignal_service::USER_AGENT);
    let mut coming = service.get_attachment(&from).await.map_err(|e| if e.to_string().contains(NOT_THERE) { NOT_THERE } else { "no connection" })?;
    let mut bytes = Vec::new();
    futures::AsyncReadExt::read_to_end(&mut coming.stream, &mut bytes).await.map_err(|_| "the connection broke")?;
    if coming.content_length.is_some_and(|all| all != bytes.len() as u64) {
        return Err("the connection broke");
    }
    Ok(bytes)
}

/// A file that the phone had fetched already, of which it only gave the hash
/// it has once it is open.
async fn fetch(p: ftypes::AttachmentPointer) -> Result<Vec<u8>, &'static str> {
    let AttachmentIdentifier::CdnKey(place) = p.id else { return Err("no place") };
    let bytes = download(p.secrets.cdn_number.unwrap_or(0), place).await?;
    let hash = p.secrets.digest.unwrap_or_default().split_off(history::PLAIN.len());
    open_file(bytes, &p.secrets.key.unwrap_or_default(), p.properties.size.unwrap_or(0) as usize, &hash)
}

fn open_file(mut bytes: Vec<u8>, key: &[u8], size: usize, hash: &[u8]) -> Result<Vec<u8>, &'static str> {
    use sha2::Digest;
    let key: [u8; 64] = key.try_into().map_err(|_| "no key")?;
    if bytes.len() < 64 {
        return Err("it is not whole");
    }
    libsignal_service::attachment_cipher::decrypt_in_place(key, &mut bytes).map_err(|_| "it does not open")?;
    bytes.truncate(size);
    if sha2::Sha256::digest(&bytes)[..] != *hash {
        return Err("it is another file");
    }
    Ok(bytes)
}

pub async fn run(mut requests: mpsc::UnboundedReceiver<Value>) {
    let start = loop {
        match requests.recv().await {
            Some(r) if r["op"] == "start" => break r,
            Some(_) => {}
            None => return,
        }
    };
    let folder = PathBuf::from(start["data"].as_str().unwrap_or(""));
    let key = start["key"].as_str().unwrap_or("");
    let starting = json!({"type": "state", "state": "starting", "online": true});
    say(&starting);
    let database = folder.join("signal.db").to_string_lossy().into_owned();
    let store = match DirectPresageWrapperStore::new(&database, Some(&key.to_owned())).await {
        Ok(store) => store,
        Err(e) => {
            log::error!("the database did not open: {}", source_of(&e));
            say(&json!({"type": "state", "state": "broken", "online": true}));
            while requests.recv().await.is_some() {}
            return;
        }
    };
    let cached = match cached(&database, key).await {
        Ok(cached) => cached,
        Err(e) => {
            log::error!("the database's name is not one: {e}");
            say(&json!({"type": "state", "state": "broken", "online": true}));
            while requests.recv().await.is_some() {}
            return;
        }
    };
    let files = files_folder();
    let _ = std::fs::remove_dir_all(&files);
    let account = Rc::new(Account::new(store.clone(), cached, files.clone(), Shelf::open(&folder, key), starting));
    tokio::task::spawn_local(account.clone().tell_changes());
    tokio::task::spawn_local(account.clone().expire());

    let receiving = async {
        let mut wait = 1;
        loop {
            let began = std::time::Instant::now();
            if let Err(e) = Manager::new(store.clone(), Client(account.clone())).receive().await {
                let e = ftypes::Error::from(e);
                log::warn!("{}", source_of(&e));
                account.wrong(&e);
            }
            *account.handle.borrow_mut() = None;
            if ["signed-out", "unavailable"].iter().any(|s| account.state.borrow()["state"] == *s) {
                std::future::pending::<()>().await;
            }
            // A code to scan lasts about a minute and then there is a new one.
            // Anything quicker than that went wrong.
            wait = if began.elapsed() > Duration::from_secs(20) { 1 } else { (wait * 2).min(60) };
            tokio::time::sleep(Duration::from_secs(wait)).await;
        }
    };
    let asking = async {
        while let Some(request) = requests.recv().await {
            tokio::task::spawn_local(account.clone().asked(request));
        }
    };
    tokio::select! {
        () = receiving => {}
        () = asking => {}
    }
    account.cached.close().await;
    // Messages has gone, and with it who the open files were for.
    let handle = account.handle();
    if let Some(handle) = handle {
        let _ = tokio::time::timeout(Duration::from_secs(1), handle.shutdown_receive()).await;
    }
    account.shelf.borrow().save();
    let _ = std::fs::remove_dir_all(files);
}

/// Newer records have the id as bytes, older ones as text.
fn whose(c: &presage::proto::ContactRecord) -> Option<uuid::Uuid> {
    uuid::Uuid::from_slice(&c.aci_binary).ok().or_else(|| c.aci.parse().ok()).filter(|id| !id.is_nil())
}

#[cfg(test)]
mod tests {
    use super::*;
    use libsignal_service::content::{Content, ContentBody, Metadata, sync_message::Sent};
    use libsignal_service::protocol::DeviceId;
    use presage::proto::{BodyRange, DataMessage, ReceiptMessage as Receipt, body_range, receipt_message};
    use presage::store::{ContentsStore, Thread as Stored};

    const OWN: &str = "11111111-dcc3-4d11-975f-74d61598733f";
    const ANA: &str = "22222222-dcc3-4d11-975f-74d61598733f";
    const KEY: &str = "0011223344556677889900112233445566778899001122334455667788990011";

    fn who(id: &str) -> ServiceId {
        ServiceId::parse_from_service_id_string(id).unwrap()
    }

    fn content(sender: &str, when: i64, body: impl Into<ContentBody>) -> Content {
        let device: DeviceId = 1u32.try_into().unwrap();
        Content {
            metadata: Metadata {
                sender: who(sender),
                sender_device: device,
                destination: who(OWN),
                server_guid: None,
                client_timestamp: at(when),
                server_timestamp: at(when),
                needs_receipt: false,
                unidentified_sender: false,
                was_plaintext: false,
                pni_verified: None,
            },
            body: body.into(),
        }
    }

    fn data(when: i64, body: &str) -> DataMessage {
        DataMessage { body: Some(body.into()), timestamp: Some(when as u64), ..Default::default() }
    }

    struct Bench {
        account: Rc<Account>,
        folder: PathBuf,
    }

    impl Bench {
        async fn new(name: &str) -> Self {
            let folder = std::env::temp_dir().join(format!("vergos-signal-{name}-{}", std::process::id()));
            std::fs::create_dir_all(&folder).unwrap();
            let store = DirectPresageWrapperStore::new(folder.join("signal.db").to_str().unwrap(), Some(&KEY.to_owned())).await.unwrap();
            let cached = cached(folder.join("signal.db").to_str().unwrap(), KEY).await.unwrap();
            let account = Account::new(store, cached, folder.join("files"), Shelf::open(&folder, KEY), json!({"state": "ready"}));
            account.own.set(Some(AccountId(who(OWN))));
            Self { account: Rc::new(account), folder }
        }

        // As presage does it: into the database first, then on to the client.
        async fn comes(&self, c: Content) {
            let store = self.account.store.presage_store();
            store.save_message(&Stored::Contact(who(ANA)), c.clone()).await.unwrap();
            let messages: Vec<ReceivedMessage> = ftypes::convert::from_presage::message(c, self.account.store.clone()).await.unwrap().into();
            for m in messages {
                self.account.arrived(m).await;
            }
        }

        async fn sent(&self, when: i64, body: &str) {
            let sent = Sent { destination_service_id: Some(ANA.into()), timestamp: Some(when as u64), message: Some(data(when, body)), ..Default::default() };
            let sync = SyncMessage { content: Some(sync_message::Content::Sent(sent)), ..Default::default() };
            self.comes(content(OWN, when, sync)).await;
        }

        async fn texts(&self, count: usize) -> (Vec<String>, bool) {
            let t = self.account.history(&chat(), count).await.unwrap();
            let texts = t["messages"].as_array().unwrap().iter().map(|m| m["text"].as_str().unwrap().to_owned()).collect();
            (texts, t["more"].as_bool().unwrap())
        }

        async fn chat(&self) -> Value {
            self.account.describe(&chat(), false).await.unwrap_or(Value::Null)
        }
    }

    fn chat() -> String {
        format!("c:{ANA}")
    }

    fn run<F: Future<Output = ()>>(f: F) {
        let runtime = tokio::runtime::Builder::new_current_thread().enable_all().build().unwrap();
        tokio::task::LocalSet::new().block_on(&runtime, f);
    }

    // The phone's list of contacts comes after the history, without keys.
    #[test]
    fn a_picture_is_looked_at_again_after_a_day() {
        assert!(face_is_due(None, 5));
        assert!(!face_is_due(Some(0), FACE_IS_NEW - 1));
        assert!(face_is_due(Some(0), FACE_IS_NEW));
        assert!(!face_is_due(Some(-FACE_IS_NEW + FACE_RETRY), FACE_RETRY - 1));
        assert!(face_is_due(Some(-FACE_IS_NEW + FACE_RETRY), FACE_RETRY));
    }

    // Only the one person's picture and profile go, and both can go back.
    #[test]
    fn a_kept_picture_can_be_let_go() {
        use presage::store::ContentsStore;
        run(async {
            let b = Bench::new("face").await;
            let mut store = b.account.store.presage_store();
            let (ana, ben): (uuid::Uuid, _) = (ANA.parse().unwrap(), uuid::Uuid::from_u128(77));
            let key = ProfileKey::create([7; 32]);
            let profile = || libsignal_service::Profile { avatar: Some("profiles/one".into()), ..Default::default() };
            for one in [ana, ben] {
                store.save_profile(one, key, profile()).await.unwrap();
                store.save_profile_avatar(one, key, &vec![1, 2, 3]).await.unwrap();
            }
            forget_person(&b.account.cached, ana).await.unwrap();
            assert!(store.profile(ana, key).await.unwrap().is_none());
            assert!(store.profile_avatar(ana, key).await.unwrap().is_none());
            assert!(store.profile_key(&ServiceId::Aci(ana.into())).await.unwrap().is_some());
            assert_eq!(store.profile_avatar(ben, key).await.unwrap(), Some(vec![1, 2, 3]));
            store.save_profile(ana, key, profile()).await.unwrap();
            store.save_profile_avatar(ana, key, &vec![4]).await.unwrap();
            assert_eq!(store.profile_avatar(ana, key).await.unwrap(), Some(vec![4]));
            forget_group(&b.account.cached, &[9; 32]).await.unwrap();
        });
    }

    #[test]
    fn a_new_picture_has_a_new_name() {
        run(async {
            let b = Bench::new("face-name").await;
            let a = &b.account;
            assert_eq!(a.face_name(&chat()), format!("face:{}", chat()));
            a.new_faces.borrow_mut().insert(chat(), 2);
            assert_eq!(a.face_name(&chat()), format!("face:{}?2", chat()));
            a.asked_for_face.borrow_mut().insert(chat(), now());
            let kept = a.keep_face(&chat(), b"picture").unwrap();
            assert_eq!(a.file(&chat(), "", &a.face_name(&chat())).await.as_deref(), kept.to_str());
        });
    }

    #[test]
    fn keys_outlast_the_list_of_contacts() {
        run(async {
            let b = Bench::new("keys").await;
            let ana: uuid::Uuid = ANA.parse().unwrap();
            let person = |key: Vec<u8>| presage::model::contacts::Contact {
                uuid: ana,
                phone_number: None,
                name: "Ana".into(),
                verified: Default::default(),
                profile_key: key,
                expire_timer: 0,
                expire_timer_version: 1,
                inbox_position: 0,
                avatar: None,
            };
            assert!(b.account.keep_person(person(vec![7; 32])).await.is_ok());
            b.account.store.presage_store().save_contact(&person(vec![])).await.unwrap();
            let there = b.account.store.contacts().await.unwrap();
            assert_eq!(there[0].secrets.profile_key.map(|k| k.get_bytes()), Some([7; 32]));

            assert!(!b.account.keep_key(ana, &[7; 32]).await);
            assert!(!b.account.keep_key(ana, &[]).await);
            assert!(b.account.keep_key(ana, &[8; 32]).await);
        });
    }

    #[test]
    fn a_contact_is_known_by_either_id() {
        use presage::proto::ContactRecord;
        let ana: uuid::Uuid = ANA.parse().unwrap();
        assert_eq!(whose(&ContactRecord { aci: ANA.into(), ..Default::default() }), Some(ana));
        assert_eq!(whose(&ContactRecord { aci_binary: ana.as_bytes().to_vec(), ..Default::default() }), Some(ana));
        assert_eq!(whose(&ContactRecord::default()), None);
    }

    #[test]
    fn a_chat_from_the_first_message_on() {
        run(async {
            let b = Bench::new("chat").await;
            assert!(b.chat().await.is_null(), "nobody has written yet");
            let start = now() - 400 * DAY;
            for n in 0..5 {
                b.comes(content(ANA, start + n * 90 * DAY, data(start + n * 90 * DAY, &format!("m{n}")))).await;
            }
            assert_eq!(b.texts(2).await, (vec!["m3".into(), "m4".into()], true));
            assert_eq!(b.texts(50).await.0.len(), 5);
            assert!(!b.texts(50).await.1, "that is the beginning");
            assert_eq!(b.chat().await["unread"], 5);
            assert_eq!(b.chat().await["last"]["text"], "m4");

            b.account.read(&chat(), true).await;
            assert_eq!(b.chat().await["unread"], 0);
            b.account.read(&chat(), false).await;
            assert_eq!(b.chat().await["unread"], 1, "marked as unread by hand");

            // A new program finds the same without being told.
            let again = Account::new(b.account.store.clone(), b.account.cached.clone(), b.folder.join("files"), Shelf::open(&b.folder, KEY), json!({}));
            again.own.set(b.account.own.get());
            assert_eq!(again.describe(&chat(), false).await.unwrap()["last"]["text"], "m4");
        });
    }

    #[test]
    fn what_was_sent_from_the_phone_and_read_there() {
        run(async {
            let b = Bench::new("phone").await;
            let t = now() - 5000;
            b.sent(t, "from the phone").await;
            assert_eq!(b.chat().await["last"]["state"], "sent");
            assert_eq!(b.chat().await["unread"], 0);
            let receipt = Receipt { r#type: Some(receipt_message::Type::Read as i32), timestamp: vec![t as u64] };
            b.comes(content(ANA, t + 100, receipt)).await;
            let h = b.account.history(&chat(), 9).await.unwrap();
            assert_eq!(h["messages"][0]["state"], "read");

            b.comes(content(ANA, t + 200, data(t + 200, "answer"))).await;
            assert_eq!(b.chat().await["unread"], 1);
            Client(b.account.clone()).synced(Synced::Read(vec![(AccountId(who(ANA)), t + 200)])).await;
            assert_eq!(b.chat().await["unread"], 0, "read on the phone");
        });
    }

    #[test]
    fn one_that_could_not_be_sent_stays_and_can_go_again() {
        run(async {
            let b = Bench::new("unsent").await;
            b.account.clone().asked(json!({"op": "send", "chat": chat(), "text": " hello ", "files": []})).await;
            let h = b.account.history(&chat(), 9).await.unwrap();
            let m = &h["messages"][0];
            assert_eq!((m["text"].as_str(), m["state"].as_str(), m["error"].as_str()), (Some("hello"), Some("failed"), Some("offline")));
            assert_eq!(b.chat().await["last"]["state"], "failed");
            let id = m["id"].as_str().unwrap().to_owned();
            b.account.clone().asked(json!({"op": "retry", "chat": chat(), "message": id})).await;
            assert_eq!(b.texts(9).await.0, ["hello"], "once, however often it is tried");
            // Signal gives it back as sent, with the same time.
            b.sent(shown::message_of(&id).unwrap().timestamp.timestamp_millis(), "hello").await;
            assert_eq!(b.texts(9).await.0, ["hello"]);
            assert_eq!(b.chat().await["last"]["state"], "sent");
            b.account.clone().asked(json!({"op": "send", "chat": chat(), "text": "", "files": ["/nowhere/a.png"]})).await;
            assert_eq!(b.chat().await["last"]["error"], "file");
        });
    }

    #[test]
    fn deleting_searching_and_disappearing() {
        run(async {
            let b = Bench::new("delete").await;
            let t = now() - 9000;
            for (n, words) in ["the red boat", "a blue boat", "nothing"].iter().enumerate() {
                b.comes(content(ANA, t + n as i64, data(t + n as i64, words))).await;
            }
            b.account.tell(None).await;
            b.account.read_people().await;
            let found = b.account.search("BOAT").await;
            // Only chats Signal knows the person of can be found by name.
            assert!(found.len() == 2 || b.account.threads.borrow().is_empty());
            b.account.delete(&chat(), &format!("{ANA}/{}", t + 2)).await;
            assert_eq!(b.chat().await["last"]["text"], "a blue boat");
            assert_eq!(b.chat().await["unread"], 2);
            b.account.delete(&chat(), &format!("{ANA}/{}", t + 1)).await;
            b.account.delete(&chat(), &format!("{ANA}/{t}")).await;
            assert!(b.chat().await.is_null(), "an empty chat goes");
        });
    }

    #[test]
    fn answers_reactions_and_changes() {
        run(async {
            use presage::proto::{EditMessage as Edited, data_message};
            let b = Bench::new("more").await;
            let t = now() - 9000;
            let style = |start, length, s| BodyRange { start: Some(start), length: Some(length), associated_value: Some(body_range::AssociatedValue::Style(s)) };
            let mut first = data(t, "\u{1f600} so bold");
            first.body_ranges = vec![style(6, 4, body_range::Style::Bold as i32)];
            b.comes(content(ANA, t, first)).await;
            let id = format!("{ANA}/{t}");
            let react = |when: i64, emoji: &str, remove| DataMessage {
                reaction: Some(data_message::Reaction { emoji: Some(emoji.into()), remove: Some(remove), target_author_aci: Some(ANA.into()), target_sent_timestamp: Some(t as u64), ..Default::default() }),
                timestamp: Some(when as u64),
                ..Default::default()
            };
            b.comes(content(ANA, t + 1, react(t + 1, "👍", false))).await;
            b.comes(content(ANA, t + 2, react(t + 2, "🔥", false))).await;
            let mut answer = data(t + 3, "agreed");
            answer.quote = Some(data_message::Quote { id: Some(t as u64), author_aci: Some(ANA.into()), text: Some("so bold".into()), ..Default::default() });
            b.comes(content(ANA, t + 3, answer)).await;
            let edit = Edited { target_sent_timestamp: Some((t + 3) as u64), data_message: Some(data(t + 4, "agreed!")) };
            b.comes(content(ANA, t + 4, edit)).await;
            let h = b.account.history(&chat(), 9).await.unwrap();
            let m = &h["messages"][0];
            assert_eq!(m["marks"][0], json!({"from": 6, "length": 4, "kind": "bold"}));
            assert_eq!(m["reactions"], json!([{"emoji": "🔥", "count": 1, "mine": false, "own": true}]), "the last one counts");
            let m = &h["messages"][1];
            assert_eq!((m["reply"]["id"].as_str(), m["reply"]["text"].as_str()), (Some(id.as_str()), Some("so bold")));
            assert_eq!((m["text"].as_str(), m["edited"].as_bool()), (Some("agreed!"), Some(true)));
            b.comes(content(ANA, t + 5, react(t + 5, "🔥", true))).await;
            assert_eq!(b.account.history(&chat(), 9).await.unwrap()["messages"][0]["reactions"], json!([]));

            let may = b.account.can(&chat(), &id).await;
            assert_eq!((may["reply"].as_bool(), may["edit"].as_bool(), may["everyone"].as_bool()), (Some(true), Some(false), Some(false)), "it is Ana's");
            b.sent(t + 6, "mine").await;
            let may = b.account.can(&chat(), &format!("{OWN}/{}", t + 6)).await;
            assert_eq!((may["edit"].as_bool(), may["everyone"].as_bool()), (Some(true), Some(true)));

            b.account.clone().writes(&chat(), AccountId(who(ANA)), true);
            assert_eq!(b.chat().await["typing"].as_array().unwrap().len(), 1);
            b.comes(content(ANA, t + 7, data(t + 7, "there"))).await;
            assert_eq!(b.chat().await["typing"], json!([]), "it has come");
            b.account.clone().asked(json!({"op": "send", "chat": chat(), "text": "", "files": ["/nowhere/a.m4a"], "voice": 4, "reply": id})).await;
            assert_eq!((b.chat().await["last"]["kind"].as_str(), b.chat().await["last"]["error"].as_str()), (Some("voice"), Some("file")));
        });
    }

    #[test]
    fn odd_messages_do_no_harm() {
        run(async {
            let b = Bench::new("odd").await;
            let t = now() - 9000;
            let mention = |start, length| BodyRange {
                start: Some(start),
                length: Some(length),
                associated_value: Some(body_range::AssociatedValue::MentionAci(ANA.into())),
            };
            let mut far = data(t, "hi");
            far.body_ranges = vec![mention(900, 5), mention(u32::MAX, 2)];
            b.comes(content(ANA, t, far)).await;
            let mut cut = data(t + 1, "\u{1f600}x");
            cut.body_ranges = vec![mention(0, 2)];
            b.comes(content(ANA, t + 1, cut)).await;
            let mut once = data(t + 2, "");
            once.is_view_once = Some(true);
            let pointer = |mime: &str, flags| AttachmentPointer { content_type: Some(mime.into()), flags: Some(flags), attachment_identifier: Some(AttachmentIdentifier::CdnId(1)), ..Default::default() };
            once.attachments = vec![pointer("image/jpeg", 0)];
            b.comes(content(ANA, t + 2, once)).await;
            let mut voice = data(t + 3, "");
            voice.attachments = vec![pointer("audio/aac", 1)];
            b.comes(content(ANA, t + 3, voice)).await;
            let h = b.account.history(&chat(), 9).await.unwrap();
            let kinds: Vec<_> = h["messages"].as_array().unwrap().iter().map(|m| (m["kind"].as_str().unwrap(), m["parts"].as_array().unwrap().len())).collect();
            assert_eq!(kinds.last(), Some(&("voice", 1)), "{kinds:?}");
            assert!(kinds.contains(&("unknown", 0)), "seen once means seen on the phone");
            assert_eq!(h["messages"][0]["text"], "hi");
        });
    }

    // The history from the phone

    mod made_up {
        pub use crate::history::backup::*;
        use prost::Message as _;

        pub const BEA: &str = "33333333-dcc3-4d11-975f-74d61598733f";
        pub const GROUP: [u8; 32] = [7; 32];

        pub fn aci(id: &str) -> Vec<u8> {
            hex::decode(id.replace('-', "")).unwrap()
        }

        fn person(who: &str, given: &str, shares: bool) -> recipient::Destination {
            recipient::Destination::Contact(Contact { aci: Some(aci(who)), profile_given_name: Some(given.into()), profile_sharing: shares, e164: Some(447_700_900_123), profile_key: Some(vec![5; 32]), ..Default::default() })
        }

        /// 1 is this account, 2 Ana, 3 Bea who is only in the group, 4 the
        /// group, 5 somebody without an account.
        pub fn start(timer: u64) -> Vec<frame::Item> {
            let member = |who: &str| group::Member { user_id: aci(who), role: 1, ..Default::default() };
            let title = |t: &str| Some(group::GroupAttributeBlob { content: Some(group::group_attribute_blob::Content::Title(t.into())) });
            let snapshot = group::GroupSnapshot { title: title("Allotment"), version: 3, members: vec![member(super::OWN), member(super::ANA), member(BEA)], ..Default::default() };
            let people = [
                recipient::Destination::Self_(Default::default()),
                person(super::ANA, "Ana", true),
                person(BEA, "Bea", false),
                recipient::Destination::Group(Group { master_key: GROUP.to_vec(), snapshot: Some(snapshot), ..Default::default() }),
                recipient::Destination::Contact(Contact { e164: Some(447_700_900_999), ..Default::default() }),
            ];
            let mut all: Vec<_> = people.into_iter().zip(1..).map(|(d, id)| frame::Item::Recipient(Recipient { id, destination: Some(d) })).collect();
            all.push(frame::Item::Chat(Chat { id: 1, recipient_id: 2, pinned_order: Some(1), expiration_timer_ms: Some(timer), ..Default::default() }));
            all.push(frame::Item::Chat(Chat { id: 2, recipient_id: 4, mute_until_ms: Some(i64::MAX as u64), ..Default::default() }));
            all.push(frame::Item::Chat(Chat { id: 3, recipient_id: 5, ..Default::default() }));
            all
        }

        pub fn came(chat_id: u64, author_id: u64, when: i64, read: bool, item: chat_item::Item) -> ChatItem {
            let way = chat_item::IncomingMessageDetails { date_received: when as u64, read, ..Default::default() };
            ChatItem { chat_id, author_id, date_sent: when as u64, directional_details: Some(chat_item::DirectionalDetails::Incoming(way)), item: Some(item), ..Default::default() }
        }

        pub fn went(chat_id: u64, when: i64, read_by: Option<u64>, item: chat_item::Item) -> ChatItem {
            let status = |recipient_id| SendStatus { recipient_id, delivery_status: Some(send_status::DeliveryStatus::Read(Default::default())), ..Default::default() };
            let way = chat_item::OutgoingMessageDetails { send_status: read_by.map(status).into_iter().collect(), ..Default::default() };
            ChatItem { chat_id, author_id: 1, date_sent: when as u64, directional_details: Some(chat_item::DirectionalDetails::Outgoing(way)), item: Some(item), ..Default::default() }
        }

        pub fn words(body: &str) -> StandardMessage {
            StandardMessage { text: Some(Text { body: body.into(), body_ranges: vec![] }), ..Default::default() }
        }

        pub fn text(body: &str) -> chat_item::Item {
            chat_item::Item::StandardMessage(words(body))
        }

        /// Packed and locked as the phone does it.
        pub fn archive(items: Vec<frame::Item>, key: &[u8; 32]) -> Vec<u8> {
            use std::io::Write;
            let mut plain = BackupInfo { version: 1, ..Default::default() }.encode_length_delimited_to_vec();
            for item in items {
                plain.extend(Frame { item: Some(item) }.encode_length_delimited_to_vec());
            }
            let mut packed = flate2::write::GzEncoder::new(Vec::new(), flate2::Compression::fast());
            packed.write_all(&plain).unwrap();
            let mut bytes = packed.finish().unwrap();
            // Phones hide how much there is.
            bytes.extend([0; 300]);
            let own = super::own();
            let key = libsignal_service::libsignal_account_keys::BackupKey(*key);
            let key: libsignal_service::libsignal_account_keys::BackupKey = key;
            let id = key.derive_backup_id(&own);
            let mut keys = [0u8; 64];
            hkdf::Hkdf::<sha2::Sha256>::new(None, &key.0).expand_multi_info(&[b"20241007_SIGNAL_BACKUP_ENCRYPT_MESSAGE_BACKUP:", &id.0], &mut keys).unwrap();
            keys.rotate_left(32);
            libsignal_service::attachment_cipher::encrypt_in_place([9; 16], keys, &mut bytes);
            bytes
        }
    }
    use made_up::{came, text, went};

    const PHONE: [u8; 32] = [3; 32];

    fn own() -> libsignal_service::protocol::Aci {
        let ServiceId::Aci(own) = who(OWN) else { panic!() };
        own
    }

    fn reader() -> Reader {
        Reader::new(own(), ProfileKey::create([1; 32]), now())
    }

    impl Bench {
        async fn hands_over(&self, items: Vec<made_up::frame::Item>) {
            let bytes = history::unlock(made_up::archive(items, &PHONE), &PHONE, own()).unwrap();
            assert!(self.account.take_in(bytes, reader()).await.is_ok());
        }
    }

    fn group() -> String {
        shown::chat_id(&ftypes::convert::from_presage::thread(Stored::Group(made_up::GROUP)))
    }

    #[test]
    fn what_a_phone_hands_over() {
        run(async {
            use made_up::*;
            let b = Bench::new("history").await;
            let t = now() - 40 * DAY;
            // One that came while the history was on its way, and is in it too.
            b.comes(content(ANA, t + 9000, data(t + 9000, "newest"))).await;

            let mut bold = words("so bold, @");
            bold.text.as_mut().unwrap().body_ranges = vec![
                BodyRange { start: 3, length: 4, associated_value: Some(body_range::AssociatedValue::Style(1)) },
                BodyRange { start: 9, length: 1, associated_value: Some(body_range::AssociatedValue::MentionAci(aci(BEA))) },
            ];
            // An older clock than the message has must not hide it.
            let react = |author_id, emoji: &str, when: i64| Reaction { emoji: emoji.into(), author_id, sent_timestamp: when as u64, sort_order: 1 };
            bold.reactions = vec![react(1, "👍", t - 500), react(2, "🔥", t + 1)];
            let mut answer = words("agreed!");
            answer.quote = Some(Quote { target_sent_timestamp: Some(t as u64), author_id: 2, text: Some(Text { body: "so bold".into(), ..Default::default() }), ..Default::default() });
            let mut edited = went(1, t + 2000, Some(2), chat_item::Item::StandardMessage(answer));
            edited.revisions = vec![went(1, t + 1000, None, text("agreed"))];
            let hash = <sha2::Sha256 as sha2::Digest>::digest(b"a picture").to_vec();
            let file = |place: Option<&str>| MessageAttachment {
                pointer: Some(FilePointer {
                    content_type: Some("image/jpeg".into()),
                    width: Some(40),
                    height: Some(30),
                    locator_info: Some(file_pointer::LocatorInfo {
                        key: vec![4; 64],
                        size: 9,
                        transit_cdn_key: place.map(Into::into),
                        transit_cdn_number: Some(3),
                        transit_tier_upload_timestamp: Some(t as u64),
                        integrity_check: Some(file_pointer::locator_info::IntegrityCheck::PlaintextHash(hash.clone())),
                        ..Default::default()
                    }),
                    ..Default::default()
                }),
                ..Default::default()
            };
            let pictures = StandardMessage { attachments: vec![file(Some("here")), file(None)], ..Default::default() };
            let mut broken = words("\u{1f600} odd");
            broken.text.as_mut().unwrap().body_ranges = vec![BodyRange { start: 1, length: 1, associated_value: Some(body_range::AssociatedValue::Style(1)) }];
            let mut over = came(1, 2, t + 5000, true, text("over"));
            (over.expires_in_ms, over.expire_start_date) = (Some(1000), Some((t + 5000) as u64));

            let mut items = start(0);
            for item in [
                came(1, 2, t, true, chat_item::Item::StandardMessage(bold)),
                edited,
                came(1, 2, t + 3000, true, chat_item::Item::StandardMessage(pictures)),
                came(1, 2, t + 4000, true, chat_item::Item::StandardMessage(broken)),
                over,
                came(1, 2, t + 6000, true, chat_item::Item::RemoteDeletedMessage(RemoteDeletedMessage {})),
                came(1, 2, t + 7000, true, chat_item::Item::ViewOnceMessage(ViewOnceMessage::default())),
                came(1, 2, t + 9000, false, text("newest")),
                came(2, 3, t + 100, true, text("who has the key?")),
                went(2, t + 200, Some(3), text("me")),
                came(2, 2, t + 300, false, text("thanks")),
                came(3, 5, t + 400, true, text("by SMS")),
                came(9, 2, t + 500, true, text("of no chat")),
            ] {
                items.push(frame::Item::ChatItem(item));
            }
            b.hands_over(items.clone()).await;
            // Again, as after a restart in the middle: nothing is there twice.
            b.hands_over(items).await;

            let h = b.account.history(&chat(), 50).await.unwrap();
            let m = h["messages"].as_array().unwrap();
            let seen: Vec<_> = m.iter().map(|m| (m["text"].as_str().unwrap(), m["kind"].as_str().unwrap())).collect();
            assert_eq!(seen, [("so bold, @Bea", ""), ("agreed!", ""), ("", "picture"), ("\u{1f600} odd", ""), ("", "unknown"), ("newest", "")]);
            assert_eq!(m[0]["marks"], json!([{"from": 3, "length": 4, "kind": "bold"}]));
            assert_eq!(m[0]["reactions"].as_array().unwrap().len(), 2);
            assert_eq!((m[1]["edited"].as_bool(), m[1]["state"].as_str(), m[1]["out"].as_bool()), (Some(true), Some("read"), Some(true)));
            assert_eq!(m[1]["reply"]["id"], format!("{ANA}/{t}"));
            assert_eq!((m[2]["parts"][0]["gone"].as_bool(), m[2]["parts"][1]["gone"].as_bool()), (Some(false), Some(true)));
            assert_eq!(b.account.file(&chat(), m[2]["id"].as_str().unwrap(), "1").await, None);
            assert_eq!(h["more"], false);
            let c = b.chat().await;
            assert_eq!((c["name"].as_str(), c["unread"].as_u64(), c["pinned"].as_bool(), c["muted"].as_bool()), (Some("Ana"), Some(1), Some(true), Some(false)));

            let h = b.account.history(&group(), 50).await.unwrap();
            let m = h["messages"].as_array().unwrap();
            assert_eq!((h["name"].as_str(), h["people"].as_u64(), h["muted"].as_bool(), h["unread"].as_u64()), (Some("Allotment"), Some(3), Some(true), Some(1)));
            assert_eq!(m.iter().map(|m| m["by"].as_str().unwrap()).collect::<Vec<_>>(), ["Bea", "", "Ana"]);
            assert_eq!(m[1]["state"], "read");
            assert_eq!(b.account.listed.borrow().len(), 2, "no chat with a number that is not on Signal");
            let people = b.account.people();
            assert!(people.iter().any(|p| p["name"] == "Ana") && !people.iter().any(|p| p["name"] == "Bea"), "{people:?}");
        });
    }

    #[test]
    fn files_only_the_phone_has() {
        run(async {
            use presage::proto::sync_message::attachment_backfill_response::{AttachmentData, AttachmentDataList};
            let b = Bench::new("again").await;
            let t = now() - 100 * DAY;
            let file = |place| AttachmentPointer { content_type: Some("image/jpeg".into()), key: Some(vec![1; 64]), width: Some(40), attachment_identifier: Some(place), ..Default::default() };
            let gone = || file(AttachmentIdentifier::CdnId(0));
            let two = DataMessage { attachments: vec![gone(), gone()], timestamp: Some(t as u64), ..Default::default() };
            b.comes(content(ANA, t, two)).await;
            let id = format!("{ANA}/{t}");
            let part = async |n: usize| b.account.history(&chat(), 9).await.unwrap()["messages"][0]["parts"][n].clone();
            assert_eq!((part(0).await["gone"].as_bool(), part(0).await["again"].as_str()), (Some(true), None));

            // Nobody to ask yet, which can be tried again.
            b.account.clone().fetch_again(chat(), id.clone());
            assert!(matches!(b.account.again.borrow().values().next(), Some(Again::Asked(_))));
            tokio::time::sleep(Duration::from_millis(50)).await;
            assert_eq!(part(0).await["again"], "failed");

            let request = request_for(&chat(), &id).unwrap();
            let Some(sync_message::Content::AttachmentBackfillRequest(request)) = request.content else { panic!() };
            let answer = |data| Files { target_message: request.target_message.clone(), target_conversation: request.target_conversation.clone(), data: Some(data) };
            let list = |files: Vec<FileData>| answer(FilesData::Attachments(AttachmentDataList { attachments: files.into_iter().map(|f| AttachmentData { data: Some(f) }).collect(), long_text: None }));
            let new = || FileData::Attachment(AttachmentPointer { width: None, ..file(AttachmentIdentifier::CdnKey("new".into())) });
            b.account.clone().came_again(list(vec![FileData::Status(0), new()])).await;
            assert_eq!((part(0).await["again"].as_str(), part(1).await["gone"].as_bool(), part(1).await["width"].as_u64()), (Some("asked"), Some(false), Some(40)));
            b.account.clone().came_again(list(vec![FileData::Status(1), new()])).await;
            assert_eq!((part(0).await["again"].as_str(), part(1).await["gone"].as_bool()), (Some("lost"), Some(false)));
            b.account.clone().came_again(list(vec![new(), new()])).await;
            assert_eq!((part(0).await["gone"].as_bool(), part(0).await["again"].as_str()), (Some(false), None));
            // One that Signal let go of after all.
            b.account.gone(&chat(), &id, 1).await;
            assert_eq!((part(0).await["gone"].as_bool(), part(1).await["gone"].as_bool()), (Some(false), Some(true)));
            b.account.clone().came_again(answer(FilesData::Error(0))).await;
            assert_eq!(part(1).await["again"], "lost");
            assert_eq!(b.texts(9).await.0.len(), 1);
        });
    }

    #[test]
    fn archived_until_something_new_comes() {
        run(async {
            use made_up::{frame, start};
            let b = Bench::new("archived").await;
            let t = now() - 5 * DAY;
            let mut items = start(0);
            for item in &mut items {
                if let frame::Item::Chat(c) = item {
                    c.archived = c.id == 1;
                }
            }
            items.push(frame::Item::ChatItem(came(1, 2, t, true, text("long ago"))));
            b.hands_over(items).await;
            assert_eq!(b.chat().await["archived"], true);
            b.comes(content(ANA, t + 9, data(t + 9, "new"))).await;
            assert_eq!(b.chat().await["archived"], false);
        });
    }

    #[test]
    fn what_disappears_from_the_history_and_what_stays() {
        run(async {
            use made_up::{ChatItem, frame, start};
            let b = Bench::new("ends").await;
            let t = now() - 5 * DAY;
            // The chat has a timer of a day now, and did not always.
            let mut items = start(DAY as u64);
            let mut soon = came(1, 2, t + 10, true, text("nearly over"));
            (soon.expires_in_ms, soon.expire_start_date) = (Some(DAY as u64), Some((now() - DAY + 1500) as u64));
            let old: [ChatItem; 4] = [went(1, t, None, text("mine, before")), came(1, 2, t + 5, true, text("theirs, before")), soon, went(1, t + 20, None, text("last"))];
            items.extend(old.into_iter().map(frame::Item::ChatItem));
            b.hands_over(items).await;
            assert_eq!(b.texts(9).await.0.len(), 4);
            tokio::task::spawn_local(b.account.clone().expire());
            tokio::time::sleep(Duration::from_millis(3200)).await;
            assert_eq!(b.texts(9).await.0, ["mine, before", "theirs, before", "last"]);
        });
    }

    #[test]
    fn the_archive_itself() {
        let packed = |items| history::unlock(made_up::archive(items, &PHONE), &PHONE, own());
        let locked = made_up::archive(made_up::start(0), &PHONE);
        assert_eq!(history::unlock(locked.clone(), &[4; 32], own()), Err(Unreadable::Locked));
        assert_eq!(history::unlock(locked[..locked.len() - 9].to_vec(), &PHONE, own()), Err(Unreadable::Locked));
        assert_eq!(history::unlock(vec![1; 20], &PHONE, own()), Err(Unreadable::Cut));
        let good = packed(made_up::start(0)).unwrap();
        assert_eq!(history::read(&good, &mut reader(), |_, _| true), Ok(()));
        assert_eq!(history::read(&good[..40], &mut reader(), |_, _| true), Err(Unreadable::Cut));
        assert_eq!(history::read(b"", &mut reader(), |_, _| true), Err(Unreadable::Cut));

        // Made by Signal, with the key and the account its tests have.
        use libsignal_service::libsignal_account_keys::BackupKey;
        let account = libsignal_service::protocol::Aci::from_uuid_bytes([0x11; 16]);
        let key: BackupKey = BackupKey::derive_from_account_entropy_pool(&"m".repeat(64).parse().unwrap());
        let sample = history::unlock(include_bytes!("../tests/signal-sample.encrypted").to_vec(), &key.0, account).unwrap();
        let mut found = 0;
        let mut theirs = Reader::new(account, ProfileKey::create([1; 32]), now());
        assert_eq!(history::read(&sample, &mut theirs, |b, _| { found += usize::from(matches!(b, Brought::Chat(_))); true }), Ok(()));
        assert_eq!(found, 1, "its one chat, with oneself");
    }

    #[test]
    fn a_file_the_phone_had_opened() {
        let hash = <sha2::Sha256 as sha2::Digest>::digest(b"a picture");
        let mut bytes = b"a picture\0\0\0\0".to_vec();
        libsignal_service::attachment_cipher::encrypt_in_place([9; 16], [4; 64], &mut bytes);
        assert_eq!(open_file(bytes.clone(), &[4; 64], 9, &hash), Ok(b"a picture".to_vec()));
        assert!(open_file(bytes.clone(), &[4; 64], 8, &hash).is_err());
        assert!(open_file(bytes, &[5; 64], 9, &hash).is_err());
    }

    /// How long a large one takes: cargo test --release -- --ignored --nocapture
    #[test]
    #[ignore]
    fn a_large_history() {
        run(async {
            use made_up::{frame, start};
            const COUNT: i64 = 20_000;
            let b = Bench::new("large").await;
            let t = now() - 300 * DAY;
            let mut items = start(0);
            items.extend((0..COUNT).map(|n| frame::Item::ChatItem(if n % 3 == 0 { went(1, t + n * 1000, Some(2), text("so I said that")) } else { came(1, 2, t + n * 1000, true, text("a line of some length about nothing much")) })));
            let timed = std::time::Instant::now();
            b.hands_over(items).await;
            println!("{COUNT} taken in after {:?}", timed.elapsed());
            let timed = std::time::Instant::now();
            assert_eq!(b.texts(50).await.0.len(), 50);
            println!("newest 50 after {:?}", timed.elapsed());
            let timed = std::time::Instant::now();
            assert_eq!(b.account.search("I said").await.len(), 100);
            println!("searched after {:?}", timed.elapsed());
            let timed = std::time::Instant::now();
            b.account.stored(&chat(), &shown::message_of(&format!("{ANA}/{}", t + 1000)).unwrap()).await.unwrap();
            println!("one old message after {:?}", timed.elapsed());
        });
    }
}
