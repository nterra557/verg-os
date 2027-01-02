pragma Singleton

import QtCore
import QtQuick
import Vergos.UI as UI

// What the "Messages for VERGOS" design adds to the kit: the bubbles, the
// round pictures, a few icons, and how a time is written.
QtObject {
    id: look

    // How loud videos are: the next one is as loud as the last was left.
    readonly property Settings sound: Settings {
        category: "video"
        property real volume: 0.5
        property bool muted: false
        // As the system's own slider: halfway sounds half as loud.
        readonly property real level: Math.pow(volume, 3)
    }
    // The one video in a chat that plays with its sound; the others are silent.
    property string loud: ""

    function mixed(under: color, over: color, share: real): color {
        return Qt.rgba(under.r + (over.r - under.r) * share, under.g + (over.g - under.g) * share, under.b + (over.b - under.b) * share, 1);
    }

    // Behind the chat in a window: a step deeper than the list.
    readonly property color deep: UI.Style.contrast ? "#000000" : UI.Style.dark ? UI.Style.tinted(21, 23, 30, 1) : "#fbfbfc"
    readonly property color bubble: UI.Style.contrast ? "#000000" : UI.Style.dark ? UI.Style.tinted(41, 44, 54, 1) : "#e9eaed"
    readonly property color bubbleMine: UI.Style.contrast ? UI.Style.accent : UI.Style.glacier ? (UI.Style.dark ? "#35486f" : "#d3dff8")
        : UI.Style.dark ? mixed(deep, UI.Style.accent, 0.32) : mixed("#ffffff", UI.Style.accent, 0.21)
    readonly property color inkMine: UI.Style.contrast ? UI.Style.textOnAccent : UI.Style.dark ? "#ffffff" : Qt.rgba(0, 0, 0, 0.9)
    readonly property color sub: UI.Style.inkAlpha(0.6, 0.6)
    readonly property color field: UI.Style.contrast ? "#000000" : UI.Style.dark ? Qt.rgba(1, 1, 1, 0.06) : "#ffffff"
    readonly property color fieldEdge: UI.Style.contrast ? UI.Style.contrastEdge : UI.Style.dark ? Qt.rgba(1, 1, 1, 0.12) : Qt.rgba(0, 0, 0, 0.16)
    readonly property color panel: UI.Style.contrast ? "#000000" : UI.Style.dark ? UI.Style.tinted(35, 37, 41, 1) : "#f0f0f0"
    readonly property string found: UI.Style.dark ? "#5b7099" : "#c4d5fb"

    readonly property var faces: [["#ff9a8b", "#d9577a"], ["#6cc3ff", "#2f74d6"], ["#7fd8a4", "#2f9464"], ["#ffc56b", "#e0862f"],
        ["#c3a1ff", "#7b52d6"], ["#ff9cc7", "#d44c87"], ["#7fd6cf", "#2a8f93"], ["#9aa6c4", "#59658a"]]

    readonly property string compose: "M12 3H5a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h14a2 2 0 0 0 2-2v-7M18.4 2.6a1 1 0 0 1 3 3l-9 9a2 2 0 0 1-.9.5l-2.9.8a.5.5 0 0 1-.6-.6l.8-2.9a2 2 0 0 1 .5-.8z"
    readonly property string side: "M5 3h14a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2zM15 3v18"
    readonly property string enlarge: "M15 3h6v6M21 3l-7 7M3 21l7-7M9 21H3v-6"
    readonly property string clip: "M16 6l-8.414 8.586a2 2 0 0 0 2.829 2.829l8.414-8.586a4 4 0 1 0-5.657-5.657l-8.379 8.551a6 6 0 1 0 8.485 8.485l8.379-8.551"
    readonly property string calendarPlus: "M16 18h6M16 2v3M19 15v6M21 11.5V5a2 2 0 0 0-2-2H5a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h8.3M3 9h18M8 2v3"
    readonly property string pause: "M8 5v14M16 5v14"
    readonly property string answer: "M9 14L4 9l5-5M4 9h9a7 7 0 0 1 7 7v4"
    readonly property string person: "M16 21v-2a4 4 0 0 0-4-4H6a4 4 0 0 0-4 4v2M5 7a4 4 0 1 0 8 0a4 4 0 1 0-8 0zM19 8v6M22 11h-6"
    readonly property string smile: "M2 12a10 10 0 1 0 20 0a10 10 0 1 0-20 0zM15 10V9M16.5 15a6 6 0 0 1-9 0M9 10V9"

    readonly property var logos: ({
        signal: { colour: "#3B45FD", path: "M12 0q-.934 0-1.83.139l.17 1.111a11 11 0 0 1 3.32 0l.172-1.111A12 12 0 0 0 12 0M9.152.34A12 12 0 0 0 5.77 1.742l.584.961a10.8 10.8 0 0 1 3.066-1.27zm5.696 0-.268 1.094a10.8 10.8 0 0 1 3.066 1.27l.584-.962A12 12 0 0 0 14.848.34M12 2.25a9.75 9.75 0 0 0-8.539 14.459c.074.134.1.292.064.441l-1.013 4.338 4.338-1.013a.62.62 0 0 1 .441.064A9.7 9.7 0 0 0 12 21.75c5.385 0 9.75-4.365 9.75-9.75S17.385 2.25 12 2.25m-7.092.068a12 12 0 0 0-2.59 2.59l.909.664a11 11 0 0 1 2.345-2.345zm14.184 0-.664.909a11 11 0 0 1 2.345 2.345l.909-.664a12 12 0 0 0-2.59-2.59M1.742 5.77A12 12 0 0 0 .34 9.152l1.094.268a10.8 10.8 0 0 1 1.269-3.066zm20.516 0-.961.584a10.8 10.8 0 0 1 1.27 3.066l1.093-.268a12 12 0 0 0-1.402-3.383M.138 10.168A12 12 0 0 0 0 12q0 .934.139 1.83l1.111-.17A11 11 0 0 1 1.125 12q0-.848.125-1.66zm23.723.002-1.111.17q.125.812.125 1.66c0 .848-.042 1.12-.125 1.66l1.111.172a12.1 12.1 0 0 0 0-3.662M1.434 14.58l-1.094.268a12 12 0 0 0 .96 2.591l-.265 1.14 1.096.255.36-1.539-.188-.365a10.8 10.8 0 0 1-.87-2.35m21.133 0a10.8 10.8 0 0 1-1.27 3.067l.962.584a12 12 0 0 0 1.402-3.383zm-1.793 3.848a11 11 0 0 1-2.345 2.345l.664.909a12 12 0 0 0 2.59-2.59zm-19.959 1.1L.357 21.48a1.8 1.8 0 0 0 2.162 2.161l1.954-.455-.256-1.095-1.953.455a.675.675 0 0 1-.81-.81l.454-1.954zm16.832 1.769a10.8 10.8 0 0 1-3.066 1.27l.268 1.093a12 12 0 0 0 3.382-1.402zm-10.94.213-1.54.36.256 1.095 1.139-.266c.814.415 1.683.74 2.591.961l.268-1.094a10.8 10.8 0 0 1-2.35-.869zm3.634 1.24-.172 1.111a12.1 12.1 0 0 0 3.662 0l-.17-1.111q-.812.125-1.66.125a11 11 0 0 1-1.66-.125" },
        telegram: { colour: "#26A5E4", path: "M11.944 0A12 12 0 0 0 0 12a12 12 0 0 0 12 12 12 12 0 0 0 12-12A12 12 0 0 0 12 0a12 12 0 0 0-.056 0zm4.962 7.224c.1-.002.321.023.465.14a.506.506 0 0 1 .171.325c.016.093.036.306.02.472-.18 1.898-.962 6.502-1.36 8.627-.168.9-.499 1.201-.82 1.23-.696.065-1.225-.46-1.9-.902-1.056-.693-1.653-1.124-2.678-1.8-1.185-.78-.417-1.21.258-1.91.177-.184 3.247-2.977 3.307-3.23.007-.032.014-.15-.056-.212s-.174-.041-.249-.024c-.106.024-1.793 1.14-5.061 3.345-.48.33-.913.49-1.302.48-.428-.008-1.252-.241-1.865-.44-.752-.245-1.349-.374-1.297-.789.027-.216.325-.437.893-.663 3.498-1.524 5.83-2.529 6.998-3.014 3.332-1.386 4.025-1.627 4.476-1.635z" },
        whatsapp: { colour: "#25D366", path: "M17.472 14.382c-.297-.149-1.758-.867-2.03-.967-.273-.099-.471-.148-.67.15-.197.297-.767.966-.94 1.164-.173.199-.347.223-.644.075-.297-.15-1.255-.463-2.39-1.475-.883-.788-1.48-1.761-1.653-2.059-.173-.297-.018-.458.13-.606.134-.133.298-.347.446-.52.149-.174.198-.298.298-.497.099-.198.05-.371-.025-.52-.075-.149-.669-1.612-.916-2.207-.242-.579-.487-.5-.669-.51-.173-.008-.371-.01-.57-.01-.198 0-.52.074-.792.372-.272.297-1.04 1.016-1.04 2.479 0 1.462 1.065 2.875 1.213 3.074.149.198 2.096 3.2 5.077 4.487.709.306 1.262.489 1.694.625.712.227 1.36.195 1.871.118.571-.085 1.758-.719 2.006-1.413.248-.694.248-1.289.173-1.413-.074-.124-.272-.198-.57-.347m-5.421 7.403h-.004a9.87 9.87 0 0 1 -5.031 -1.378l-.361-.214-3.741.982.998-3.648-.235-.374a9.86 9.86 0 0 1 -1.51 -5.26c.001-5.45 4.436-9.884 9.888-9.884 2.64 0 5.122 1.03 6.988 2.898a9.825 9.825 0 0 1 2.893 6.994c-.003 5.45-4.437 9.884-9.885 9.884m8.413-18.297A11.815 11.815 0 0 0 12.05 0C5.495 0 .16 5.335.157 11.892c0 2.096.547 4.142 1.588 5.945L.057 24l6.305-1.654a11.882 11.882 0 0 0 5.683 1.448h.005c6.554 0 11.89-5.335 11.893-11.893a11.821 11.821 0 0 0 -3.48 -8.413z" }
    })

    function dayStart(when: date): double {
        return new Date(when.getFullYear(), when.getMonth(), when.getDate()).getTime();
    }
    function daysAgo(ms: double): int {
        return Math.round((dayStart(new Date()) - dayStart(new Date(ms))) / 86400000);
    }
    function clock(ms: double): string {
        return Qt.locale(UI.RegionFormat.time).toString(new Date(ms), UI.TimeFormat.shortFormat);
    }
    function longDay(when: date): string {
        return Qt.locale().toString(when, UI.RegionFormat.weekdayAndDay);
    }
    // In the list: the time today, then Yesterday, the weekday, the date.
    function shortTime(ms: double): string {
        const ago = daysAgo(ms);
        if (!ms) {
            return "";
        }
        return ago <= 0 ? clock(ms) : ago === 1 ? qsTr("Yesterday") : ago < 7 ? Qt.locale().toString(new Date(ms), "ddd")
             : new Date(ms).toLocaleDateString(Qt.locale(UI.RegionFormat.time), Locale.ShortFormat);
    }
    // Over the first message of a day.
    function day(ms: double): string {
        const ago = daysAgo(ms);
        return ago <= 0 ? qsTr("Today") : ago === 1 ? qsTr("Yesterday") : ago < 7 ? Qt.locale().toString(new Date(ms), "dddd") : longDay(new Date(ms));
    }

    function escaped(text: string): string {
        return text.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/\n/g, " ");
    }

    function plain(message: var): string {
        if (!message) {
            return "";
        }
        return (message.code || message.sensitive) && Phone.hideCodes ? qsTr("Verification code") : note(message) || kindOf(message)
            || (message.text ? message.text.replace(/\s+/g, " ") : message.picture ? qsTr("Picture") : message.file ? qsTr("File") : "");
    }
    // What a message that is more than its words is called.
    function kindOf(message: var): string {
        const words = (message.text ?? "").replace(/\s+/g, " ");
        switch (message.kind) {
        case "sticker": return words ? qsTr("%1 Sticker", "an emoji, then the word").arg(words) : qsTr("Sticker");
        case "picture": return words || qsTr("Picture");
        case "video": return words || qsTr("Video");
        case "gif": return words || qsTr("GIF");
        case "voice": return words || qsTr("Voice message");
        case "file": return words || qsTr("File");
        case "place": return qsTr("Location");
        case "contact": return words ? qsTr("Contact: %1").arg(words) : qsTr("Contact");
        case "poll": return words ? qsTr("Poll: %1").arg(words) : qsTr("Poll");
        case "call": return qsTr("Call");
        case "unknown": return words || qsTr("A message this app cannot show yet");
        }
        return "";
    }
    // What happened in a group, which nobody wrote.
    function note(message: var): string {
        const who = message.out ? qsTr("You") : message.by || qsTr("Someone");
        switch (message.kind) {
        case "note-joined": return qsTr("%1 joined").arg(who);
        case "note-left": return qsTr("%1 left").arg(who);
        case "note-registered": return qsTr("Joined Telegram");
        case "note-pinned": return qsTr("%1 pinned a message").arg(who);
        case "note-changed": return qsTr("%1 changed the group").arg(who);
        }
        return "";
    }
    // Under the name of a conversation: a number, or what it is on.
    function under(conversation: var): string {
        const numbers = (conversation.numbers ?? []).join(", ");
        const service = Phone.services.find(s => s.id === conversation.service)?.title ?? "";
        if (!service) {
            return numbers === conversation.name ? "" : numbers;
        }
        const many = conversation.people ?? 0;
        const what = conversation.kind === "channel" ? (many > 0 ? qsTr("%Ln subscribers", "", many) : qsTr("Channel"))
            : conversation.kind === "group" && many > 0 ? qsTr("%Ln members", "", many) : numbers;
        return what ? qsTr("%1, %2", "Telegram, then a number or how many members").arg(service).arg(what) : service;
    }
    function writing(conversation: var): string {
        const who = conversation.typing ?? [];
        return who.length === 0 ? "" : !conversation.group ? qsTr("Writing") : who.length === 1 ? qsTr("%1 is writing").arg(who[0]) : qsTr("%Ln people are writing", "", who.length);
    }
    // Who is there now, or what it is on.
    function about(conversation: var): string {
        const now = writing(conversation);
        const seen = conversation.seen ?? 0;
        return now ? now : conversation.here ? qsTr("Online") : seen > 0 ? qsTr("Last seen %1", "a time, a weekday or a date").arg(daysAgo(seen) <= 0 ? clock(seen) : shortTime(seen)) : under(conversation);
    }
    readonly property var web: /\b((?:https?:\/\/|www\.)[^\s<>"]*[^\s<>".,;:!?)\]'])/gi
    // The marks of a message whose service sends none: its web addresses.
    function marksOf(message: var, text: string): var {
        if ((message.marks ?? []).length > 0) {
            return message.marks;
        }
        const found = [];
        const all = new RegExp(web);
        for (let one = all.exec(text); one; one = all.exec(text)) {
            found.push({ from: one.index, length: one[0].length, kind: "link", url: (/^www/i.test(one[0]) ? "https://" : "") + one[0] });
        }
        return found;
    }
    function html(text: string): string {
        return text.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/ {2}/g, " &nbsp;").replace(/\n/g, "<br>");
    }
    // Bold words, links and so on, which can lie over one another.
    function rich(text: string, marks: var, link: color, ink: color, shown: bool): string {
        const ends = new Set([0, text.length]);
        for (const m of marks) {
            ends.add(Math.max(0, Math.min(text.length, m.from)));
            ends.add(Math.max(0, Math.min(text.length, m.from + m.length)));
        }
        const at = Array.from(ends).sort((a, b) => a - b);
        let out = "";
        for (let i = 0; i + 1 < at.length; ++i) {
            const here = marks.filter(m => m.from <= at[i] && m.from + m.length >= at[i + 1]);
            const has = kind => here.some(m => m.kind === kind);
            let piece = html(text.slice(at[i], at[i + 1]));
            if (has("code")) piece = "<span style=\"font-family:monospace\">" + piece + "</span>";
            if (has("bold")) piece = "<b>" + piece + "</b>";
            if (has("italic")) piece = "<i>" + piece + "</i>";
            if (has("underline")) piece = "<u>" + piece + "</u>";
            if (has("strike")) piece = "<s>" + piece + "</s>";
            const to = here.find(m => m.kind === "link");
            if (has("spoiler") && !shown) {
                // The ink over itself, until it is clicked.
                piece = "<a href=\"spoiler:\" style=\"text-decoration:none;color:" + ink + ";background-color:" + ink + "\">" + html(text.slice(at[i], at[i + 1])) + "</a>";
            } else if (to) {
                piece = "<a style=\"color:" + link + "\" href=\"" + html(to.url ?? "").replace(/"/g, "%22") + "\">" + piece + "</a>";
            }
            out += piece;
        }
        return out;
    }
    // How large a picture is drawn: as it is, no larger than there is room.
    function fitted(part: var, widest: real): size {
        const w = part.width ?? 0;
        const h = part.height ?? 0;
        if (part.round) {
            return Qt.size(200, 200);
        }
        if (w <= 0 || h <= 0) {
            return Qt.size(Math.min(260, widest), 174);
        }
        const most = Math.min(320, widest);
        const by = Math.min(most / w, 340 / h, Math.max(1, 200 / w));
        return Qt.size(Math.max(Math.min(140, most), Math.round(w * by)), Math.max(80, Math.round(h * by)));
    }
    // 1:05
    function length(seconds: int): string {
        return Math.floor(seconds / 60) + ":" + String(seconds % 60).padStart(2, "0");
    }

    // The line under a name.
    function preview(message: var): string {
        const text = plain(message);
        return !message || text.length === 0 ? "" : note(message) ? text : message.out ? qsTr("You: %1").arg(text) : message.by ? qsTr("%1: %2").arg(message.by).arg(text) : text;
    }
}
