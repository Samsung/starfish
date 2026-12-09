// Starfish's testdriver vendor adapter: wpt_server.py serves this file as
// /resources/testdriver-vendor.js. There is no WebDriver endpoint, so a
// command is carried out by script in the page under test.
(function () {
    "use strict";
    const internal = window.test_driver_internal;
    internal.in_automation = true;

    // shortcut: a script click carries no user activation, which nothing in
    // Starfish gates on yet; dispatch real input once something does.
    internal.click = async function (element) {
        element.click();
    };

    // The commands below drive the engine's input path through the
    // simulate* hooks, which only STARFISH_ENABLE_TEST builds expose.
    if (typeof simulateKeyDown !== "function") {
        return;
    }

    // WebDriver's code points for non-printable keys
    // (https://w3c.github.io/webdriver/#keyboard-actions), as the key names
    // the hooks accept. Anything else is sent as the character itself,
    // except an unmapped WebDriver key (U+E000-U+F8FF, e.g. Control): the
    // hooks would drop it, and the test would run without that key held.
    const KEYS = {
        "": "Backspace", "": "Tab", "": "Enter",
        "": "Enter", "": "ShiftLeft", "": "Escape",
        "": " ", "": "PageUp", "": "PageDown",
        "": "End", "": "Home", "": "ArrowLeft",
        "": "ArrowUp", "": "ArrowRight", "": "ArrowDown",
        "": "Delete", "": "ShiftRight",
    };
    function keyName(value) {
        if (KEYS[value]) {
            return KEYS[value];
        }
        if (/^[-]$/.test(value)) {
            throw new Error("key U+" + value.charCodeAt(0).toString(16).toUpperCase() +
                            " is not supported");
        }
        return value;
    }
    const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms || 0));

    // https://w3c.github.io/webdriver/#element-send-keys
    internal.send_keys = async function (element, keys) {
        element.focus();
        for (const key of keys) {
            simulateKeyDown(keyName(key));
            simulateKeyUp(keyName(key));
            await wait();
        }
    };

    // https://w3c.github.io/webdriver/#dfn-in-view-center-point
    function inViewCenter(element) {
        const rect = element.getClientRects()[0] || element.getBoundingClientRect();
        const left = Math.max(0, rect.left);
        const top = Math.max(0, rect.top);
        const right = Math.min(window.innerWidth, rect.right);
        const bottom = Math.min(window.innerHeight, rect.bottom);
        return [Math.floor((left + right) / 2), Math.floor((top + bottom) / 2)];
    }

    function performPointer(source, action, pointer) {
        const touch = source.parameters && source.parameters.pointerType === "touch";
        switch (action.type) {
        case "pointerMove": {
            let [x, y] = [action.x || 0, action.y || 0];
            if (action.origin === "pointer") {
                x += pointer.x;
                y += pointer.y;
            } else if (action.origin instanceof Element) {
                const [cx, cy] = inViewCenter(action.origin);
                x += cx;
                y += cy;
            }
            pointer.x = x;
            pointer.y = y;
            if (!touch) {
                simulateMouseMove(x, y);
            } else if (pointer.down) {
                simulateTouchMove(x, y);
            }
            return;
        }
        case "pointerDown":
        case "pointerUp": {
            // The hooks only press the primary button.
            if (action.button) {
                throw new Error("pointer button " + action.button + " is not supported");
            }
            const down = action.type === "pointerDown";
            pointer.down = down;
            if (touch) {
                (down ? simulateTouchStart : simulateTouchEnd)(pointer.x, pointer.y);
            } else {
                (down ? simulateMouseDown : simulateMouseUp)(pointer.x, pointer.y);
            }
            return;
        }
        case "pointerCancel":
            pointer.down = false;
            if (touch) {
                simulateTouchCancel(pointer.x, pointer.y);
            }
            return;
        }
        throw new Error("pointer action " + action.type + " is not supported");
    }

    // https://w3c.github.io/webdriver/#perform-actions: one tick at a time,
    // each lasting as long as its longest action.
    internal.action_sequence = async function (sources, context) {
        if (context && context !== window) {
            throw new Error("action_sequence() in another context is not supported");
        }
        const pointers = new Map();
        const ticks = Math.max(0, ...sources.map((source) => source.actions.length));
        for (let i = 0; i < ticks; i++) {
            let duration = 0;
            for (const source of sources) {
                const action = source.actions[i];
                if (!action) {
                    continue;
                }
                duration = Math.max(duration, action.duration || 0);
                if (action.type === "pause") {
                    continue;
                }
                if (source.type === "key") {
                    (action.type === "keyDown" ? simulateKeyDown : simulateKeyUp)(
                        keyName(action.value));
                } else if (source.type === "pointer") {
                    if (!pointers.has(source.id)) {
                        pointers.set(source.id, {x: 0, y: 0, down: false});
                    }
                    performPointer(source, action, pointers.get(source.id));
                } else {
                    throw new Error(source.type + " input is not supported");
                }
            }
            await wait(duration);
        }
    };
})();
