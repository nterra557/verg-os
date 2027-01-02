//! The chats a phone hands over when it is linked, in the format of Signal's
//! own backups (proto/backup.proto, which is theirs). What is in there
//! becomes the same messages that Signal's service would have brought.

use std::collections::{BTreeMap, HashMap, HashSet};
use std::io::{BufReader, Cursor, Read};

use flate2::read::GzDecoder;
use ftypes::convert::from_presage::{self, DummyMessageConversionAdditionalDataProvider};
use libsignal_service::content::{Content, ContentBody, Metadata, sync_message::Sent};
use libsignal_service::groups_v2::{Role, Timer};
use libsignal_service::libsignal_account_keys::BackupKey;
use libsignal_service::prelude::{ProfileKey, phonenumber};
use libsignal_service::protocol::{Aci, DeviceId, ServiceId};
use presage::model::contacts::Contact;
use presage::model::groups::{Group, Member};
use presage::proto::attachment_pointer::AttachmentIdentifier;
use presage::proto::{
    AttachmentPointer, BodyRange, DataMessage, EditMessage, GroupContextV2, ReceiptMessage, SyncMessage, body_range, data_message, receipt_message, sync_message,
};
use presage::store::Thread;
use prost::Message as _;

use crate::shown;

#[allow(clippy::all, clippy::pedantic)]
pub mod backup {
    include!(concat!(env!("OUT_DIR"), "/signal.backup.rs"));
}
use backup as b;

const DAY: i64 = 86_400_000;
/// Signal's servers keep a file this long.
const KEPT: i64 = 45 * DAY;
/// No frame is near this. One that says so is not a frame.
const FRAME: u64 = 64 << 20;
/// A mute this long was meant for good. A shorter one runs out on the phone,
/// and nothing would end it here.
const FOR_GOOD: i64 = 365 * DAY;

/// Before the hash of a file as it is once it is opened. Signal's own field
/// for a hash is of the locked file, and a phone only still knows that of
/// files it has not fetched.
pub const PLAIN: &[u8] = b"plain:";

/// A chat as the phone had it.
pub struct Chat {
    pub id: String,
    pub pinned: bool,
    pub muted: bool,
    pub marked: bool,
    pub archived: bool,
}

pub struct Message {
    pub thread: Thread,
    pub chat: String,
    pub id: String,
    pub sender: String,
    pub when: i64,
    pub out: bool,
    pub unread: bool,
    /// When it disappears, for one whose time has started. None for one that
    /// stays, and also for one that nobody has read yet.
    pub ends: Option<i64>,
    pub stays: bool,
    /// The message, and what was done to it later.
    pub rows: Vec<Content>,
}

pub enum Brought {
    Chat(Chat),
    Message(Box<Message>),
    Rows(Thread, Vec<Content>),
    /// Also whether the person is somebody to write to, and not only met in
    /// a group.
    Person(Box<Contact>, bool),
    Group([u8; 32], Box<Group>),
}

#[derive(Debug, PartialEq, Eq)]
pub enum Unreadable {
    Locked,
    Cut,
}

/// Opens what the phone sent: IV, AES and HMAC as in every file of Signal's,
/// with keys that come from the one it gave us while linking.
pub fn unlock(mut bytes: Vec<u8>, key: &[u8; 32], own: Aci) -> Result<Vec<u8>, Unreadable> {
    let key: BackupKey = BackupKey(*key);
    let id = key.derive_backup_id(&own);
    let mut keys = [0u8; 64];
    hkdf::Hkdf::<sha2::Sha256>::new(None, &key.0)
        .expand_multi_info(&[b"20241007_SIGNAL_BACKUP_ENCRYPT_MESSAGE_BACKUP:", &id.0], &mut keys)
        .map_err(|_| Unreadable::Locked)?;
    // Theirs has the HMAC's half first.
    keys.rotate_left(32);
    if bytes.len() < 64 {
        return Err(Unreadable::Cut);
    }
    libsignal_service::attachment_cipher::decrypt_in_place(keys, &mut bytes).map_err(|_| Unreadable::Locked)?;
    Ok(bytes)
}

/// Reads it from beginning to end, with how much of it is done in percent.
pub fn read(packed: &[u8], reader: &mut Reader, mut each: impl FnMut(Brought, u8) -> bool) -> Result<(), Unreadable> {
    let all = packed.len().max(1) as u64;
    let mut frames = BufReader::with_capacity(1 << 16, GzDecoder::new(Cursor::new(packed)));
    let mut first = true;
    while let Some(bytes) = next(&mut frames)? {
        if std::mem::take(&mut first) {
            b::BackupInfo::decode(&bytes[..]).map_err(|_| Unreadable::Cut)?;
            continue;
        }
        let done = (frames.get_ref().get_ref().position() * 100 / all).min(99) as u8;
        // One of a kind that is newer than this program is passed over.
        let Some(item) = b::Frame::decode(&bytes[..]).ok().and_then(|f| f.item) else { continue };
        if let Some(brought) = reader.frame(item)
            && !each(brought, done)
        {
            return Ok(());
        }
    }
    if first {
        return Err(Unreadable::Cut);
    }
    for brought in reader.rest() {
        if !each(brought, 99) {
            break;
        }
    }
    Ok(())
}

fn next(from: &mut impl Read) -> Result<Option<Vec<u8>>, Unreadable> {
    let mut length = 0u64;
    for n in 0..10 {
        let mut byte = [0u8];
        match from.read(&mut byte) {
            Ok(0) if n == 0 => return Ok(None),
            Ok(1) => {}
            _ => return Err(Unreadable::Cut),
        }
        length |= u64::from(byte[0] & 0x7f) << (7 * n);
        if byte[0] & 0x80 == 0 {
            if length > FRAME {
                return Err(Unreadable::Cut);
            }
            let mut bytes = vec![0; length as usize];
            from.read_exact(&mut bytes).map_err(|_| Unreadable::Cut)?;
            return Ok(Some(bytes));
        }
    }
    Err(Unreadable::Cut)
}

struct Place {
    thread: Thread,
    id: String,
    /// The database has one row for each millisecond of a chat.
    taken: HashSet<i64>,
    /// Which of this account's messages somebody has read.
    read: BTreeMap<String, Vec<u64>>,
}

pub struct Reader {
    own: Aci,
    own_key: ProfileKey,
    now: i64,
    own_ids: HashSet<u64>,
    people: HashMap<u64, (Aci, b::Contact)>,
    timers: HashMap<u64, u32>,
    groups: HashMap<u64, ([u8; 32], b::Group)>,
    chats: HashMap<u64, Place>,
    with_chat: HashSet<u64>,
}

fn aci(bytes: &[u8]) -> Option<Aci> {
    Some(Aci::from_uuid_bytes(bytes.try_into().ok()?))
}

fn millis(ms: u64) -> Option<i64> {
    i64::try_from(ms).ok().filter(|ms| chrono::DateTime::from_timestamp_millis(*ms).is_some())
}

fn both(given: &str, family: &str) -> String {
    format!("{given} {family}").trim().to_owned()
}

/// What this account's owner calls somebody, or else what they call
/// themselves.
fn name(c: &b::Contact) -> String {
    [
        c.nickname.as_ref().map(|n| both(&n.given, &n.family)).unwrap_or_default(),
        both(&c.system_given_name, &c.system_family_name),
        c.system_nickname.clone(),
        both(c.profile_given_name(), c.profile_family_name()),
    ]
    .into_iter()
    .find(|n| !n.is_empty())
    .unwrap_or_default()
}

fn ranges(ranges: &[b::BodyRange]) -> Vec<BodyRange> {
    use b::body_range::AssociatedValue as Theirs;
    ranges
        .iter()
        .filter_map(|r| {
            let value = match r.associated_value.as_ref()? {
                Theirs::MentionAci(who) => body_range::AssociatedValue::MentionAci(ServiceId::Aci(aci(who)?).service_id_string()),
                Theirs::Style(0) => return None,
                Theirs::Style(style) => body_range::AssociatedValue::Style(*style),
            };
            Some(BodyRange { start: Some(r.start), length: Some(r.length), associated_value: Some(value) })
        })
        .collect()
}

impl Reader {
    pub fn new(own: Aci, own_key: ProfileKey, now: i64) -> Self {
        Self {
            own,
            own_key,
            now,
            own_ids: HashSet::new(),
            people: HashMap::new(),
            timers: HashMap::new(),
            groups: HashMap::new(),
            chats: HashMap::new(),
            with_chat: HashSet::new(),
        }
    }

    fn frame(&mut self, item: b::frame::Item) -> Option<Brought> {
        match item {
            b::frame::Item::Recipient(r) => {
                self.recipient(r);
                None
            }
            b::frame::Item::Chat(c) => self.chat(&c).map(Brought::Chat),
            b::frame::Item::ChatItem(c) => self.message(&c).map(|m| Brought::Message(Box::new(m))),
            _ => None,
        }
    }

    fn recipient(&mut self, r: b::Recipient) {
        use b::recipient::Destination;
        match r.destination {
            // Without an ACI it is a phone number that is not on Signal.
            Some(Destination::Contact(c)) => {
                if let Some(who) = c.aci.as_deref().and_then(aci) {
                    self.people.insert(r.id, (who, c));
                }
            }
            Some(Destination::Group(g)) => {
                if let Ok(key) = g.master_key.as_slice().try_into() {
                    self.groups.insert(r.id, (key, g));
                }
            }
            Some(Destination::Self_(_)) => {
                self.own_ids.insert(r.id);
            }
            _ => {}
        }
    }

    fn who(&self, id: u64) -> Option<Aci> {
        if self.own_ids.contains(&id) { Some(self.own) } else { self.people.get(&id).map(|p| p.0) }
    }

    fn chat(&mut self, c: &b::Chat) -> Option<Chat> {
        let thread = match self.groups.get(&c.recipient_id) {
            Some((key, _)) => Thread::Group(*key),
            None => Thread::Contact(ServiceId::Aci(self.who(c.recipient_id)?)),
        };
        let id = shown::chat_id(&from_presage::thread(thread.clone()));
        self.with_chat.insert(c.recipient_id);
        self.timers.insert(c.recipient_id, u32::try_from(c.expiration_timer_ms() / 1000).unwrap_or(0));
        self.chats.insert(c.id, Place { thread, id: id.clone(), taken: HashSet::new(), read: BTreeMap::new() });
        Some(Chat {
            id,
            pinned: c.pinned_order.is_some(),
            muted: c.mute_until_ms.is_some_and(|until| i64::try_from(until).map_or(true, |until| until > self.now + FOR_GOOD)),
            marked: c.marked_unread,
            archived: c.archived,
        })
    }

    fn pointer(&self, file: &b::FilePointer, flags: u32) -> AttachmentPointer {
        use b::file_pointer::locator_info::IntegrityCheck;
        let place = file.locator_info.clone().unwrap_or_default();
        let uploaded = place.transit_tier_upload_timestamp.unwrap_or(0);
        let there = place.key.len() == 64 && !place.transit_cdn_key().is_empty() && millis(uploaded).is_some_and(|t| t == 0 || t > self.now - KEPT);
        AttachmentPointer {
            content_type: Some(file.content_type.clone().unwrap_or_else(|| "application/octet-stream".into())),
            file_name: file.file_name.clone(),
            width: file.width,
            height: file.height,
            caption: file.caption.clone(),
            blur_hash: file.blur_hash.clone(),
            flags: Some(flags),
            size: Some(place.size),
            upload_timestamp: Some(uploaded).filter(|_| there),
            cdn_number: place.transit_cdn_number,
            digest: match &place.integrity_check {
                Some(IntegrityCheck::EncryptedDigest(digest)) => Some(digest.clone()),
                Some(IntegrityCheck::PlaintextHash(hash)) => Some([PLAIN, hash].concat()),
                None => None,
            },
            // Every file needs one, and nothing is ever at 0.
            attachment_identifier: Some(if there { AttachmentIdentifier::CdnKey(place.transit_cdn_key().to_owned()) } else { AttachmentIdentifier::CdnId(0) }),
            key: Some(place.key),
            ..Default::default()
        }
    }

    fn quote(&self, q: &b::Quote) -> Option<data_message::Quote> {
        let text = q.text.clone().unwrap_or_default();
        Some(data_message::Quote {
            id: Some(millis(q.target_sent_timestamp())? as u64),
            author_aci: Some(ServiceId::Aci(self.who(q.author_id)?).service_id_string()),
            body_ranges: ranges(&text.body_ranges),
            text: Some(text.body).filter(|t| !t.is_empty()),
            attachments: q
                .attachments
                .iter()
                .map(|a| data_message::quote::QuotedAttachment {
                    content_type: a.content_type.clone(),
                    file_name: a.file_name.clone(),
                    thumbnail: Some(a.thumbnail.as_ref().and_then(|t| t.pointer.as_ref()).map_or_else(|| self.pointer(&b::FilePointer::default(), 0), |p| self.pointer(p, 0))),
                })
                .collect(),
            ..Default::default()
        })
    }

    fn words(text: &b::Text) -> DataMessage {
        DataMessage { body: Some(text.body.clone()).filter(|t| !t.is_empty()), body_ranges: ranges(&text.body_ranges), ..Default::default() }
    }

    /// The message itself. None for what Messages has no line for either when
    /// it happens now: deleted messages, calls and changes to a group.
    fn content<'a>(&self, item: &'a b::chat_item::Item) -> Option<(DataMessage, &'a [b::Reaction])> {
        use b::chat_item::Item;
        use b::message_attachment::Flag;
        match item {
            Item::StandardMessage(m) => {
                let mut data = m.text.as_ref().map(Self::words).unwrap_or_default();
                data.attachments = m
                    .attachments
                    .iter()
                    .filter_map(|a| {
                        let flags = match a.flag() {
                            Flag::None => 0,
                            Flag::VoiceMessage => 1,
                            Flag::Borderless => 2,
                            Flag::Gif => 8,
                        };
                        Some(self.pointer(a.pointer.as_ref()?, flags))
                    })
                    .collect();
                data.quote = m.quote.as_ref().and_then(|q| self.quote(q));
                Some((data, &m.reactions))
            }
            Item::StickerMessage(m) => {
                let mut file = m.sticker.as_ref()?.data.clone().unwrap_or_default();
                file.content_type.get_or_insert_with(|| "image/webp".into());
                file.file_name = None;
                Some((DataMessage { attachments: vec![self.pointer(&file, 0)], ..Default::default() }, &m.reactions))
            }
            Item::ContactMessage(m) => {
                let c = m.contact.as_ref()?;
                let n = c.name.clone().unwrap_or_default();
                let person = both(&n.given_name, &n.family_name);
                let lines = [if person.is_empty() { c.organization.clone() } else { person }];
                let lines = lines.into_iter().chain(c.number.iter().map(|n| n.value.clone())).chain(c.email.iter().map(|e| e.value.clone()));
                let body = lines.filter(|l| !l.is_empty()).collect::<Vec<_>>().join("\n");
                Some((DataMessage { body: Some(body), ..Default::default() }, &m.reactions))
            }
            Item::DirectStoryReplyMessage(m) => {
                use b::direct_story_reply_message::Reply;
                let data = match m.reply.as_ref()? {
                    Reply::TextReply(r) => Self::words(r.text.as_ref()?),
                    Reply::Emoji(e) => DataMessage { body: Some(e.clone()), ..Default::default() },
                };
                Some((data, &m.reactions))
            }
            Item::ViewOnceMessage(m) => {
                let attachments = vec![self.pointer(&b::FilePointer::default(), 0)];
                Some((DataMessage { is_view_once: Some(true), attachments, ..Default::default() }, &m.reactions))
            }
            Item::Poll(p) => {
                let options = p.options.iter().map(|o| o.option.clone()).collect();
                let poll = data_message::PollCreate { question: Some(p.question.clone()), allow_multiple: Some(p.allow_multiple), options };
                Some((DataMessage { poll_create: Some(poll), ..Default::default() }, &p.reactions))
            }
            _ => None,
        }
    }

    fn row(&self, thread: &Thread, sender: Aci, when: i64, body: impl Into<ContentBody>) -> Option<Content> {
        let time = chrono::DateTime::from_timestamp_millis(when)?;
        Some(Content {
            metadata: Metadata {
                sender: ServiceId::Aci(sender),
                sender_device: DeviceId::try_from(1u32).ok()?,
                destination: match thread {
                    Thread::Contact(who) if sender == self.own => *who,
                    _ => ServiceId::Aci(self.own),
                },
                server_guid: None,
                client_timestamp: time,
                server_timestamp: time,
                needs_receipt: false,
                unidentified_sender: false,
                was_plaintext: false,
                pni_verified: None,
            },
            body: body.into(),
        })
    }

    /// As it comes from somebody else, or from the phone for one's own.
    fn data(&self, thread: &Thread, sender: Aci, when: i64, mut data: DataMessage, edits: Option<i64>) -> Option<Content> {
        data.timestamp = Some(when as u64);
        if let Thread::Group(key) = thread {
            let revision = self.groups.values().find(|g| g.0 == *key).and_then(|g| g.1.snapshot.as_ref()).map_or(0, |s| s.version);
            data.group_v2 = Some(GroupContextV2 { master_key: Some(key.to_vec()), revision: Some(revision), group_change: None });
        }
        let edit = |data| EditMessage { target_sent_timestamp: edits.map(|t| t as u64), data_message: Some(data) };
        if sender != self.own {
            return if edits.is_some() { self.row(thread, sender, when, edit(data)) } else { self.row(thread, sender, when, data) };
        }
        let mut sent = Sent { timestamp: Some(when as u64), ..Default::default() };
        if let Thread::Contact(who) = thread {
            sent.destination_service_id = Some(who.service_id_string());
        }
        if edits.is_some() {
            sent.edit_message = Some(edit(data));
        } else {
            sent.message = Some(data);
        }
        self.row(thread, sender, when, SyncMessage { content: Some(sync_message::Content::Sent(sent)), ..Default::default() })
    }

    fn message(&mut self, c: &b::ChatItem) -> Option<Message> {
        use b::chat_item::DirectionalDetails as Way;
        let place = self.chats.get(&c.chat_id)?;
        let (thread, chat) = (place.thread.clone(), place.id.clone());
        let mut taken = HashSet::new();
        let (out, unread) = match c.directional_details.as_ref()? {
            Way::Incoming(d) => (false, !d.read),
            Way::Outgoing(_) => (true, false),
            Way::Directionless(_) => return None,
        };
        let sender = if out { self.own } else { self.who(c.author_id)? };
        let (data, reactions) = self.content(c.item.as_ref()?)?;
        let when = millis(c.revisions.first().map_or(c.date_sent, |first| first.date_sent))?;

        let lasts = c.expires_in_ms.and_then(millis).filter(|t| *t > 0);
        let started = c.expire_start_date.and_then(millis).filter(|t| *t > 0);
        let ends = lasts.zip(started).map(|(lasts, started)| started.saturating_add(lasts));
        if ends.is_some_and(|ends| ends <= self.now) {
            return None;
        }

        let free = |at: i64, taken: &mut HashSet<i64>, place: &Place| {
            let mut at = at;
            while place.taken.contains(&at) || !taken.insert(at) {
                at += 1;
            }
            at
        };
        let when = free(when, &mut taken, place);
        let mut rows = vec![self.sound(&thread, sender, when, data.clone())?];
        if !c.revisions.is_empty() {
            let at = free(millis(c.date_sent)?.max(when + 1), &mut taken, place);
            if data.body.is_some() || !data.attachments.is_empty() {
                rows.extend(self.data(&thread, sender, at, DataMessage { quote: None, ..data }, Some(when)));
            }
        }
        for r in reactions {
            let (Some(who), Some(at)) = (self.who(r.author_id), millis(r.sent_timestamp)) else { continue };
            let reaction = data_message::Reaction {
                emoji: Some(r.emoji.clone()),
                remove: Some(false),
                target_author_aci: Some(ServiceId::Aci(sender).service_id_string()),
                target_sent_timestamp: Some(when as u64),
                ..Default::default()
            };
            let at = free(at.max(when + 1), &mut taken, place);
            rows.extend(self.data(&thread, who, at, DataMessage { reaction: Some(reaction), ..Default::default() }, None));
        }
        let mut reader = None;
        if let Some(Way::Outgoing(d)) = &c.directional_details {
            use b::send_status::DeliveryStatus::{Read, Viewed};
            reader = d.send_status.iter().filter(|s| matches!(s.delivery_status, Some(Read(_) | Viewed(_)))).find_map(|s| self.who(s.recipient_id)).filter(|who| *who != self.own);
        }
        let sender_id = ServiceId::Aci(sender).service_id_string();
        let place = self.chats.get_mut(&c.chat_id)?;
        place.taken.extend(taken);
        if let Some(reader) = reader {
            place.read.entry(ServiceId::Aci(reader).service_id_string()).or_default().push(when as u64);
        }
        Some(Message { id: format!("{sender_id}/{when}"), thread, chat, sender: sender_id, when, out, unread, ends, stays: lasts.is_none(), rows })
    }

    /// One message that cannot be read ends a chat there, so each is tried
    /// before it goes into the database.
    fn sound(&self, thread: &Thread, sender: Aci, when: i64, data: DataMessage) -> Option<Content> {
        let reads = |row: &Content| {
            let read = from_presage::message(row.clone(), DummyMessageConversionAdditionalDataProvider);
            matches!(futures::FutureExt::now_or_never(read), Some(Ok(from_presage::MessageConversionResult::Messages(m))) if m.iter().any(|m| m.as_rich_message().is_some()))
        };
        let row = self.data(thread, sender, when, data.clone(), None)?;
        if reads(&row) {
            return Some(row);
        }
        let plain = DataMessage { quote: None, body_ranges: vec![], ..data };
        self.data(thread, sender, when, plain, None).filter(reads)
    }

    /// What needs all of it to have been read.
    fn rest(&mut self) -> Vec<Brought> {
        let mut out = Vec::new();
        let mut chats = std::mem::take(&mut self.chats);
        for place in chats.values_mut() {
            let mut rows = Vec::new();
            for (reader, times) in std::mem::take(&mut place.read) {
                let Some(ServiceId::Aci(reader)) = ServiceId::parse_from_service_id_string(&reader) else { continue };
                // One of these is lost when a message in it is deleted, so
                // not too many share it.
                for some in times.chunks(20) {
                    let mut at = some.iter().max().map_or(0, |t| *t as i64) + 1;
                    while !place.taken.insert(at) {
                        at += 1;
                    }
                    let receipt = ReceiptMessage { r#type: Some(receipt_message::Type::Read as i32), timestamp: some.to_vec() };
                    rows.extend(self.row(&place.thread, reader, at, receipt));
                }
            }
            if !rows.is_empty() {
                out.push(Brought::Rows(place.thread.clone(), rows));
            }
        }
        for (id, (who, c)) in &self.people {
            let known = self.with_chat.contains(id) || (c.profile_sharing && c.visibility() == b::contact::Visibility::Visible);
            out.push(Brought::Person(
                Box::new(Contact {
                    uuid: (*who).into(),
                    phone_number: c.e164.and_then(|n| phonenumber::parse(None, format!("+{n}")).ok()),
                    name: name(c),
                    verified: Default::default(),
                    profile_key: c.profile_key.clone().unwrap_or_default(),
                    expire_timer: self.timers.get(id).copied().unwrap_or(0),
                    expire_timer_version: 1,
                    inbox_position: 0,
                    avatar: None,
                }),
                known,
            ));
        }
        let keys: HashMap<Aci, &Vec<u8>> = self.people.values().filter_map(|(who, c)| Some((*who, c.profile_key.as_ref()?))).collect();
        for (key, g) in self.groups.values() {
            let Some(s) = &g.snapshot else { continue };
            out.push(Brought::Group(*key, Box::new(self.group(s, &keys))));
        }
        out
    }

    fn group(&self, s: &b::group::GroupSnapshot, keys: &HashMap<Aci, &Vec<u8>>) -> Group {
        use b::group::group_attribute_blob::Content as Blob;
        let text = |blob: &Option<b::group::GroupAttributeBlob>| match blob.as_ref().and_then(|b| b.content.as_ref()) {
            Some(Blob::Title(t) | Blob::DescriptionText(t)) => t.clone(),
            _ => String::new(),
        };
        let timer = match s.disappearing_messages_timer.as_ref().and_then(|b| b.content.as_ref()) {
            Some(Blob::DisappearingMessagesDuration(duration)) if *duration > 0 => Some(Timer { duration: *duration }),
            _ => None,
        };
        let member = |m: &b::group::Member| {
            let who = aci(&m.user_id)?;
            let known = keys.get(&who).and_then(|k| <[u8; 32]>::try_from(k.as_slice()).ok());
            Some(Member {
                aci: who,
                role: if m.role() == b::group::member::Role::Administrator { Role::Administrator } else { Role::Default },
                profile_key: if who == self.own { self.own_key } else { ProfileKey::create(known.unwrap_or_default()) },
                joined_at_revision: m.joined_at_version,
                label: Some(m.label_string.clone()).filter(|l| !l.is_empty()),
                label_emoji: Some(m.label_emoji.clone()).filter(|l| !l.is_empty()),
            })
        };
        Group {
            title: text(&s.title),
            avatar: s.avatar_url.clone(),
            disappearing_messages_timer: timer,
            access_control: None,
            revision: s.version,
            members: s.members.iter().filter_map(member).collect(),
            pending_members: vec![],
            requesting_members: vec![],
            invite_link_password: s.invite_link_password.clone(),
            description: Some(text(&s.description)).filter(|d| !d.is_empty()),
        }
    }
}
