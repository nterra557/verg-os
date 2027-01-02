//! Signal's messages as Messages shows them.

use std::collections::HashMap;

use ftypes::{
    AccountId, AssociatedValue, AttachmentOrPointer, BodyRange, BodyStyle, GroupId, MainMessageContent, MessageId, MessageSubId, ReactionOperation,
    ReceiptKind, RichMessage, TextMessage,
    ThreadId,
};
use libsignal_service::protocol::ServiceId;
use presage::proto::attachment_pointer::AttachmentIdentifier;
use serde_json::{Value, json};

use crate::shelf::Unsent;

const VOICE: u32 = 1;
const GIF: u32 = 8;

pub fn person(id: &AccountId) -> String {
    id.0.service_id_string()
}

/// "c:<service id>" for a person, "g:<hex>" for a group.
pub fn chat_id(id: &ThreadId) -> String {
    match id {
        ThreadId::Contact(a) => format!("c:{}", person(a)),
        ThreadId::Group(g) => format!("g:{}", hex::encode(g.0)),
    }
}

pub fn thread_of(id: &str) -> Option<ThreadId> {
    if let Some(rest) = id.strip_prefix("c:") {
        Some(ThreadId::Contact(AccountId(ServiceId::parse_from_service_id_string(rest)?)))
    } else {
        let bytes: [u8; 32] = hex::decode(id.strip_prefix("g:")?).ok()?.try_into().ok()?;
        Some(ThreadId::Group(GroupId(bytes)))
    }
}

/// A message is its sender and when it was sent.
pub fn message_id(id: &MessageId) -> String {
    let base = format!("{}/{}", person(&id.sender), id.timestamp.timestamp_millis());
    match id.sub_id {
        MessageSubId::Primary => base,
        MessageSubId::Other(n) => format!("{base}/{n}"),
    }
}

pub fn message_of(id: &str) -> Option<MessageId> {
    let mut parts = id.split('/');
    let sender = AccountId(ServiceId::parse_from_service_id_string(parts.next()?)?);
    let timestamp = chrono::DateTime::from_timestamp_millis(parts.next()?.parse().ok()?)?;
    let sub_id = match parts.next() {
        Some(n) => MessageSubId::Other(n.parse().ok()?),
        None => MessageSubId::Primary,
    };
    Some(MessageId { sender, timestamp, sub_id })
}

/// Signal leaves one odd character where somebody is mentioned, and says
/// beside the text who it was.
pub fn named(text: &str, mentions: &[(usize, usize, String)]) -> String {
    if mentions.is_empty() {
        return text.to_owned();
    }
    let mut mentions = mentions.to_vec();
    mentions.sort_by_key(|m| m.0);
    let mut out = String::with_capacity(text.len());
    let mut at = 0;
    for (start, length, name) in mentions {
        if start < at || !text.is_char_boundary(start) || !text.is_char_boundary(start + length) {
            continue;
        }
        out += &text[at..start];
        out += "@";
        out += &name;
        at = start + length;
    }
    out += &text[at..];
    out
}

fn within(m: &(usize, usize, String), end: usize) -> bool {
    m.0 + m.1 <= end
}

/// Which words are bold and so on, counted as JavaScript does in the text
/// that has the names in it.
fn marks(text: &TextMessage, mentions: &[(usize, usize, String)]) -> Vec<Value> {
    let body = text.body.as_deref().unwrap_or("");
    let place = |at: usize| {
        let before: Vec<_> = mentions.iter().filter(|m| within(m, at)).cloned().collect();
        body.get(..at).map(|b| named(b, &before).encode_utf16().count())
    };
    text.body_ranges
        .iter()
        .filter_map(|r| {
            let kind = match r.associated_value {
                AssociatedValue::Style(BodyStyle::Bold) => "bold",
                AssociatedValue::Style(BodyStyle::Italic) => "italic",
                AssociatedValue::Style(BodyStyle::Spoiler) => "spoiler",
                AssociatedValue::Style(BodyStyle::Strikethrough) => "strike",
                AssociatedValue::Style(BodyStyle::Monospace) => "code",
                _ => return None,
            };
            let from = place(r.start)?;
            Some(json!({"from": from, "length": place(r.start.checked_add(r.length)?)?.checked_sub(from)?, "kind": kind}))
        })
        .collect()
}

fn mentions(ranges: &[BodyRange], names: &HashMap<AccountId, String>) -> Vec<(usize, usize, String)> {
    ranges
        .iter()
        .filter_map(|r| match r.associated_value {
            AssociatedValue::Mention(who) => Some((r.start, r.length, names.get(&who.account_id).cloned().unwrap_or_default())),
            AssociatedValue::Style(_) => None,
        })
        .collect()
}

/// Each person's last reaction, the ones most people chose first.
fn reactions(m: &RichMessage, own: AccountId) -> Vec<Value> {
    let mut all: Vec<_> = m.content.reactions.iter().collect();
    all.sort_by_key(|r| r.id.timestamp);
    let mut by: Vec<(AccountId, &str)> = Vec::new();
    for r in all {
        by.retain(|(who, _)| *who != r.id.sender);
        if r.content.operation == ReactionOperation::Add && !r.content.emoji.is_empty() {
            by.push((r.id.sender, &r.content.emoji));
        }
    }
    let mut counted: Vec<(&str, usize, bool)> = Vec::new();
    for (who, emoji) in by {
        match counted.iter_mut().find(|c| c.0 == emoji) {
            Some(c) => {
                c.1 += 1;
                c.2 |= who == own;
            }
            None => counted.push((emoji, 1, who == own)),
        }
    }
    counted.sort_by_key(|c| std::cmp::Reverse(c.1));
    counted.into_iter().map(|(emoji, count, mine)| json!({"emoji": emoji, "count": count, "mine": mine, "own": true})).collect()
}

fn reply(text: &TextMessage, own: AccountId, names: &HashMap<AccountId, String>) -> Value {
    let Some(q) = &text.quote else { return json!({}) };
    let out = q.quoted_message.sender == own;
    let words = named(q.body.as_deref().unwrap_or(""), &mentions(&q.body_ranges, names));
    json!({
        "id": message_id(&q.quoted_message),
        "out": out,
        "by": if out { String::new() } else { names.get(&q.quoted_message.sender).cloned().unwrap_or_default() },
        "kind": if words.is_empty() && !q.attachments.is_empty() { "picture" } else { "" },
        "text": words.chars().take(200).collect::<String>(),
    })
}

fn kind(text: &TextMessage) -> &'static str {
    let Some(first) = text.attachments.first() else { return "" };
    let flags = match first {
        AttachmentOrPointer::Pointer(p) => p.secrets.flags.unwrap_or(0),
        AttachmentOrPointer::Attachment(_) => 0,
    };
    let about = first.properties();
    let mime = about.content_type.as_deref().unwrap_or("");
    let bare = text.body.as_deref().unwrap_or("").is_empty();
    if flags & VOICE != 0 {
        "voice"
    } else if flags & GIF != 0 {
        "gif"
    } else if mime == "image/webp" && bare && about.file_name.is_none() && text.attachments.len() == 1 {
        "sticker"
    } else if mime.starts_with("image/") {
        "picture"
    } else if mime.starts_with("video/") {
        "video"
    } else {
        "file"
    }
}

fn parts(text: &TextMessage) -> Vec<Value> {
    text.attachments
        .iter()
        .enumerate()
        .map(|(n, a)| {
            let about = a.properties();
            json!({
                "id": n.to_string(),
                "mime": about.content_type.as_deref().unwrap_or("application/octet-stream"),
                "name": about.file_name.as_deref().unwrap_or(""),
                "size": about.size.unwrap_or(0),
                "width": about.width.unwrap_or(0),
                "height": about.height.unwrap_or(0),
                "seconds": 0,
                // Signal no longer has it, and the phone may.
                "gone": matches!(a, AttachmentOrPointer::Pointer(p) if matches!(p.id, AttachmentIdentifier::CdnId(0))),
            })
        })
        .collect()
}

/// None for what nobody should see: deleted ones and stories.
pub fn message(m: &RichMessage, own: AccountId, group: bool, names: &HashMap<AccountId, String>) -> Option<Value> {
    let c = &m.content;
    if c.deletion.is_some() {
        return None;
    }
    let mut words = String::new();
    let mut files = Vec::new();
    let (mut styles, mut answers) = (Vec::new(), json!({}));
    let kind = match &c.inner {
        MainMessageContent::Text(text) => {
            // An edit brings the new words and not the pictures.
            let latest = c.edits.last().map_or(text, |e| &e.content.updated);
            let mentions = mentions(&latest.body_ranges, names);
            words = named(latest.body.as_deref().unwrap_or(""), &mentions);
            styles = marks(latest, &mentions);
            answers = reply(text, own, names);
            if text.is_view_once {
                // It is for the phone, where it can be seen once.
                "unknown"
            } else {
                files = parts(text);
                kind(text)
            }
        }
        MainMessageContent::CreatePoll(poll) => {
            words = poll.question.clone();
            "poll"
        }
        MainMessageContent::Call(_) => "call",
        MainMessageContent::Payment(_) => "unknown",
        MainMessageContent::Deleted | MainMessageContent::Story(_) => return None,
    };
    let out = m.id.sender == own;
    let read = c.receipts.iter().any(|r| r.content.kind != ReceiptKind::Delivery && r.id.sender != own);
    Some(json!({
        "id": message_id(&m.id),
        "out": out,
        "by": if group && !out { names.get(&m.id.sender).cloned().unwrap_or_default() } else { String::new() },
        "text": words,
        "kind": kind,
        "time": m.id.timestamp.timestamp_millis(),
        "state": if !out { "" } else if read { "read" } else { "sent" },
        "parts": files,
        "sensitive": false,
        "code": "",
        "photo": if group && !out { format!("face:c:{}", person(&m.id.sender)) } else { String::new() },
        "marks": styles,
        "edited": !c.edits.is_empty(),
        "reactions": reactions(m, own),
        "reply": answers,
    }))
}

pub fn unsent(u: &Unsent, own: AccountId) -> Value {
    let files: Vec<Value> = u
        .files
        .iter()
        .enumerate()
        .map(|(n, path)| {
            json!({
                "id": format!("unsent-{n}"),
                "mime": mime(path),
                "name": file_name(path),
                "size": std::fs::metadata(path).map_or(0, |m| m.len()),
                "width": 0,
                "height": 0,
                "seconds": u.voice,
            })
        })
        .collect();
    let first = u.files.first().map_or("", |path| mime(path));
    json!({
        "id": format!("{}/{}", person(&own), u.at),
        "out": true,
        "by": "",
        "text": u.text,
        "kind": match first.split('/').next() {
            _ if u.voice > 0 => "voice",
            Some("image") => "picture",
            Some("video") => "video",
            Some("") | None => "",
            _ => "file",
        },
        "time": u.at,
        "state": if u.error.is_empty() { "sending" } else { "failed" },
        "error": u.error,
        "parts": files,
        "sensitive": false,
        "code": "",
    })
}

pub fn file_name(path: &str) -> String {
    std::path::Path::new(path).file_name().map_or_else(String::new, |n| n.to_string_lossy().into_owned())
}

pub fn mime(path: &str) -> &'static str {
    match path.rsplit('.').next().unwrap_or("").to_ascii_lowercase().as_str() {
        "jpg" | "jpeg" => "image/jpeg",
        "png" => "image/png",
        "webp" => "image/webp",
        "gif" => "image/gif",
        "heic" => "image/heic",
        "avif" => "image/avif",
        "mp4" | "m4v" => "video/mp4",
        "webm" => "video/webm",
        "mov" => "video/quicktime",
        "mkv" => "video/x-matroska",
        "m4a" | "aac" => "audio/aac",
        "mp3" => "audio/mpeg",
        "ogg" | "opus" => "audio/ogg",
        "wav" => "audio/wav",
        "flac" => "audio/flac",
        "pdf" => "application/pdf",
        "txt" => "text/plain",
        "zip" => "application/zip",
        _ => "application/octet-stream",
    }
}

/// The end of a file's name, for one that is about to be written.
pub fn ending(mime: &str) -> &'static str {
    match mime {
        "image/jpeg" => ".jpg",
        "image/png" => ".png",
        "image/webp" => ".webp",
        "image/gif" => ".gif",
        "video/mp4" => ".mp4",
        "video/webm" => ".webm",
        "audio/aac" | "audio/mp4" => ".m4a",
        "audio/mpeg" => ".mp3",
        "audio/ogg" => ".ogg",
        "application/pdf" => ".pdf",
        "text/plain" => ".txt",
        _ => "",
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const ANA: &str = "9d0652a3-dcc3-4d11-975f-74d61598733f";

    #[test]
    fn ids_go_there_and_back() {
        for id in [format!("c:{ANA}"), format!("g:{}", "ab".repeat(32))] {
            assert_eq!(chat_id(&thread_of(&id).unwrap()), id);
        }
        for id in [format!("{ANA}/1700000000123"), format!("{ANA}/1700000000123/2")] {
            assert_eq!(message_id(&message_of(&id).unwrap()), id);
        }
        assert!(thread_of("c:nobody").is_none() && thread_of("g:ab").is_none() && message_of("x/1").is_none() && message_of(ANA).is_none());
    }

    #[test]
    fn mentions_get_their_names() {
        let text = "😀 \u{fffc} and \u{fffc}?";
        assert_eq!(named(text, &[(13, 3, "Tom".into()), (5, 3, "Ana".into())]), "😀 @Ana and @Tom?");
        assert_eq!(named("hi", &[(5, 1, "Ana".into())]), "hi");
    }

    #[test]
    fn unsent_ones_say_why() {
        let own = AccountId(ServiceId::parse_from_service_id_string(ANA).unwrap());
        let on_its_way = Unsent { at: 7, text: "hi".into(), files: vec!["/a/b.PNG".into()], error: String::new(), ..Default::default() };
        let v = unsent(&on_its_way, own);
        assert_eq!((v["state"].as_str(), v["kind"].as_str(), v["parts"][0]["name"].as_str()), (Some("sending"), Some("picture"), Some("b.PNG")));
        assert_eq!(unsent(&Unsent { error: "offline".into(), ..on_its_way }, own)["state"], "failed");
    }
}
