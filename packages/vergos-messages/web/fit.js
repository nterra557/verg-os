// Shows WhatsApp's page one column at a time where there is no room for all
// of them. It looks at where the columns are and never at what is in them.
(() => {
    const css = document.createElement("style");
    css.textContent = `
        [data-wild="off"] { display: none !important; }
        [data-wild="on"] { flex: 1 1 100% !important; width: 100% !important; min-width: 0 !important; max-width: none !important; left: 0 !important; }
        [data-wild="up"] { min-width: 0 !important; max-width: none !important; }`;
    let marked = new Map();
    let signedIn = false;

    const inRow = el => {
        const style = getComputedStyle(el);
        return style.display.includes("grid") || style.display.includes("flex") && style.flexDirection === "row";
    };
    // The nearest ancestor that is one of the page's columns: beside others,
    // and as tall as most of the window.
    const columnOf = el => {
        for (let at = el; at.parentElement && at !== document.body; at = at.parentElement) {
            if (at.parentElement.children.length > 1 && inRow(at.parentElement) && at.parentElement.clientHeight > innerHeight * 0.7) return at;
        }
        return null;
    };
    const apply = wanted => {
        for (const el of marked.keys()) if (!wanted.has(el)) el.removeAttribute("data-wild");
        for (const [el, how] of wanted) if (el.getAttribute("data-wild") !== how) el.setAttribute("data-wild", how);
        marked = wanted;
    };

    window.wildFit = narrow => {
        if (!css.isConnected && document.head) document.head.append(css);
        const list = document.querySelector("#side");
        const chat = document.querySelector("#main");
        signedIn = signedIn && document.querySelector("#app") !== null || list !== null;
        if (!list && !chat || !narrow) {
            apply(new Map());
            return !signedIn ? "sign-in" : !list && !chat ? "other" : chat ? "chat" : "list";
        }
        let stage = chat ? "chat" : "list";
        let column = columnOf(chat ?? list);
        if (!column) {
            apply(new Map());
            return "other";
        }
        // About the contact, or a search in the chat, opens on its far side.
        for (let after = chat && column.nextElementSibling; after; after = after.nextElementSibling) {
            if (after.querySelector("header, [role=button]")) {
                column = after;
                stage = "side";
            }
        }
        const wanted = new Map([[column, "on"]]);
        for (const other of column.parentElement.children) {
            const rail = other.tagName === "HEADER" && stage === "list";
            if (other !== column && !rail && !["STYLE", "SCRIPT", "SPAN"].includes(other.tagName) && getComputedStyle(other).position !== "fixed") wanted.set(other, "off");
        }
        for (let up = column.parentElement; up && up !== document.body; up = up.parentElement) wanted.set(up, "up");
        apply(wanted);
        return stage;
    };
})();
