//! What this PC remembers about each chat beside Signal's own database: what
//! is unread, what is pinned, and what could not be sent. One file, encrypted
//! with the same key as the database, since unsent words are in it.

use std::collections::{HashMap, HashSet};
use std::path::{Path, PathBuf};

use aes_gcm::aead::{Aead, KeyInit};
use aes_gcm::{Aes256Gcm, Nonce};
use serde::{Deserialize, Serialize};

const NONCE: usize = 12;

#[derive(Clone, Debug, Default, Serialize, Deserialize)]
#[serde(default)]
pub struct Unsent {
    /// When it was written, in milliseconds. Signal knows it by this.
    pub at: i64,
    pub text: String,
    pub files: Vec<String>,
    /// The message it answers.
    pub reply: String,
    /// How long it is, for a voice message.
    pub voice: u64,
    /// Empty while it is on its way.
    pub error: String,
}

#[derive(Clone, Debug, Default, Serialize, Deserialize)]
#[serde(default)]
pub struct Chat {
    /// The newest and the oldest message, so that nobody has to read years of
    /// a chat to show its last line. None until it was looked at.
    pub last: Option<i64>,
    pub first: i64,
    /// Sender and time of each message not read yet.
    pub unread: Vec<(String, i64)>,
    pub marked: bool,
    pub pinned: bool,
    pub muted: bool,
    pub archived: bool,
    /// Something was written here from this account. Before that, a stranger
    /// is not told that their message was read.
    pub written: bool,
    pub unsent: Vec<Unsent>,
}

/// The chats the phone offered while it was linked, until they are here.
#[derive(Clone, Debug, Default, Serialize, Deserialize)]
#[serde(default)]
pub struct Offer {
    pub key: [u8; 32],
    /// When it was linked, in milliseconds.
    pub since: i64,
    /// Where the phone put them, once it has said.
    pub cdn: u32,
    pub place: String,
}

#[derive(Debug, Default, Serialize, Deserialize)]
#[serde(default)]
pub struct Shelf {
    pub chats: HashMap<String, Chat>,
    /// When each message that disappears was first seen.
    pub seen: HashMap<String, i64>,
    pub offer: Option<Offer>,
    /// Messages from the phone's history whose time to disappear is known,
    /// each with its chat.
    pub ends: HashMap<String, (String, i64)>,
    /// Recent ones from there that stay, in whatever chat they are.
    pub stays: HashSet<String>,
    /// People this account only knows from a group.
    pub strangers: HashSet<String>,
    /// The account's own setting, which the phone tells us. Until it has,
    /// nobody is told what was read.
    pub read_receipts: bool,
    /// The same, for whether others see that somebody is writing.
    pub typing: bool,
    #[serde(skip)]
    path: PathBuf,
    #[serde(skip)]
    key: Vec<u8>,
}

impl Shelf {
    pub fn open(folder: &Path, key: &str) -> Self {
        let key = hex::decode(key).unwrap_or_default();
        let path = folder.join("chats");
        let mut shelf = std::fs::read(&path).ok().and_then(|bytes| Self::unlock(&bytes, &key)).unwrap_or_default();
        shelf.path = path;
        shelf.key = key;
        // Whatever was on its way when the program ended did not get there.
        for unsent in shelf.chats.values_mut().flat_map(|c| &mut c.unsent) {
            if unsent.error.is_empty() {
                unsent.error = "unknown".into();
            }
        }
        shelf
    }

    fn unlock(bytes: &[u8], key: &[u8]) -> Option<Self> {
        let nonce = Nonce::try_from(bytes.get(..NONCE)?).ok()?;
        let plain = Aes256Gcm::new_from_slice(key).ok()?.decrypt(&nonce, &bytes[NONCE..]).ok()?;
        serde_json::from_slice(&plain).ok()
    }

    pub fn save(&self) {
        let mut nonce = [0u8; NONCE];
        let (Ok(cipher), Ok(plain), Ok(())) = (Aes256Gcm::new_from_slice(&self.key), serde_json::to_vec(self), getrandom::fill(&mut nonce)) else {
            log::error!("the chats' list could not be prepared");
            return;
        };
        let Ok(locked) = cipher.encrypt(&Nonce::from(nonce), plain.as_slice()) else { return };
        let new = self.path.with_extension("new");
        let written = std::fs::write(&new, [&nonce[..], &locked].concat()).and_then(|()| std::fs::rename(&new, &self.path));
        if let Err(e) = written {
            log::error!("the chats' list could not be saved: {e}");
        }
    }

    pub fn chat(&mut self, id: &str) -> &mut Chat {
        self.chats.entry(id.to_owned()).or_default()
    }

    /// Takes messages read elsewhere off the unread ones, and says which
    /// chats that changed.
    pub fn read_elsewhere(&mut self, read: &[(String, i64)]) -> Vec<String> {
        let mut changed = Vec::new();
        for (id, chat) in &mut self.chats {
            // One read message means everything before it was read too.
            let upto = chat.unread.iter().filter(|u| read.contains(u)).map(|u| u.1).max();
            if let Some(upto) = upto {
                chat.unread.retain(|u| u.1 > upto);
                chat.marked = false;
                changed.push(id.clone());
            }
        }
        changed
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const KEY: &str = "0011223344556677889900112233445566778899001122334455667788990011";

    fn folder(name: &str) -> PathBuf {
        let folder = std::env::temp_dir().join(format!("vergos-signal-{name}-{}", std::process::id()));
        std::fs::create_dir_all(&folder).unwrap();
        folder
    }

    #[test]
    fn keeps_words_encrypted_and_gives_them_back() {
        let folder = folder("shelf");
        let mut shelf = Shelf::open(&folder, KEY);
        shelf.chat("c:a").pinned = true;
        shelf.chat("c:a").unsent.push(Unsent { at: 5, text: "meet at the bridge".into(), ..Default::default() });
        shelf.save();
        let bytes = std::fs::read(folder.join("chats")).unwrap();
        assert!(!bytes.windows(6).any(|w| w == b"bridge"));

        let mut again = Shelf::open(&folder, KEY);
        assert!(again.chat("c:a").pinned);
        assert_eq!(again.chat("c:a").unsent[0].text, "meet at the bridge");
        assert_eq!(again.chat("c:a").unsent[0].error, "unknown", "left on its way, it did not arrive");
        assert!(Shelf::open(&folder, &KEY.replace('1', "2")).chats.is_empty());
    }

    #[test]
    fn read_elsewhere_reads_what_came_before() {
        let mut shelf = Shelf::default();
        shelf.chat("c:a").unread = vec![("a".into(), 1), ("a".into(), 2), ("a".into(), 3)];
        shelf.chat("c:b").unread = vec![("b".into(), 1)];
        assert_eq!(shelf.read_elsewhere(&[("a".into(), 2)]), ["c:a"]);
        assert_eq!(shelf.chat("c:a").unread, [("a".into(), 3)]);
        assert_eq!(shelf.chat("c:b").unread.len(), 1);
        assert!(shelf.read_elsewhere(&[("a".into(), 2)]).is_empty());
    }
}
