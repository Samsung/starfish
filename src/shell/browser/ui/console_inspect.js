// How a line typed into the console panel of `Starfish browser` is run.
//
// This file is one function expression, in parentheses. The shell (Browser.cpp) calls it
// in the page of the active tab with the typed line, and shows the string
// it returns: "R" followed by the value the line gave, "E" followed by
// the exception it threw, or "B" when the page may not use eval. The
// embedding API returns the result of a script as a string only, so the
// value is described here, inside the page.
//
// The line runs as global code (an indirect eval), so its `var` and
// function declarations stay for the next line. Its top-level `let` and
// `const` do not: they are scoped to the eval.
(function(source) {
    var kMaxItems = 100;
    var kMaxLength = 8000;

    function className(value) {
        return Object.prototype.toString.call(value).slice(8, -1);
    }

    function isNode(value) {
        return typeof Node === 'function' && value instanceof Node;
    }

    function describeNode(node) {
        if (node.nodeType === 1) {
            var text = '<' + node.localName;
            if (node.id) {
                text += ' id="' + node.id + '"';
            }
            var names = node.getAttribute('class');
            if (names) {
                text += ' class="' + names + '"';
            }
            return text + '>';
        }
        if (node.nodeType === 3) {
            return '#text ' + JSON.stringify(node.data);
        }
        return node.nodeName;
    }

    function describeFunction(value) {
        return 'function ' + (value.name || '') + '()';
    }

    // A value inside another one: on one line, without its contents.
    function brief(value) {
        if (value === null) {
            return 'null';
        }
        switch (typeof value) {
        case 'undefined':
            return 'undefined';
        case 'string':
            return JSON.stringify(value);
        case 'number':
            return Object.is(value, -0) ? '-0' : String(value);
        case 'boolean':
            return String(value);
        case 'bigint':
            return String(value) + 'n';
        case 'symbol':
            return value.toString();
        case 'function':
            return describeFunction(value);
        }
        if (Array.isArray(value)) {
            return 'Array(' + value.length + ')';
        }
        if (isNode(value)) {
            return describeNode(value);
        }
        if (value instanceof Error) {
            return String(value);
        }
        var name = className(value);
        return name === 'Object' ? '{…}' : name;
    }

    // Read the descriptor to avoid invoking this property's getter.
    // Other inspection steps, such as className, can still run page code.
    function briefProperty(object, key) {
        var property = Object.getOwnPropertyDescriptor(object, key);
        if (property && (property.get || property.set)) {
            return '(…)';
        }
        return brief(property && property.value);
    }

    function describeItems(parts, total) {
        if (total > parts.length) {
            parts.push('… ' + (total - parts.length) + ' more');
        }
        return parts.join(', ');
    }

    // The value a line gave: its own contents one level deep.
    function describe(value) {
        if (value === null || typeof value !== 'object') {
            return typeof value === 'function' ? String(value) : brief(value);
        }
        if (isNode(value)) {
            return describeNode(value);
        }
        if (value instanceof Error) {
            return value.stack ? String(value.stack) : String(value);
        }
        var parts = [];
        if (Array.isArray(value)) {
            for (var i = 0; i < value.length && i < kMaxItems; i++) {
                parts.push(briefProperty(value, i));
            }
            return '(' + value.length + ') [' +
                describeItems(parts, value.length) + ']';
        }
        var name = className(value);
        if (name === 'Date' || name === 'RegExp') {
            return String(value);
        }
        var keys = Object.keys(value);
        for (var k = 0; k < keys.length && k < kMaxItems; k++) {
            parts.push(keys[k] + ': ' + briefProperty(value, keys[k]));
        }
        return (name === 'Object' ? '' : name + ' ') + '{' +
            describeItems(parts, keys.length) + '}';
    }

    function limit(text) {
        return text.length > kMaxLength
            ? text.slice(0, kMaxLength) + '…' : text;
    }

    // A content security policy without 'unsafe-eval' binds this function
    // like any script of the page. The shell then runs the line itself.
    try {
        (0, eval)('0');
    } catch (e) {
        return 'B';
    }

    var value;
    try {
        value = (0, eval)(source);
    } catch (e) {
        var thrown;
        try {
            thrown = e instanceof Error ? String(e) : describe(e);
        } catch (e2) {
            thrown = '(an exception that cannot be shown)';
        }
        return 'E' + limit('Uncaught ' + thrown);
    }
    try {
        return 'R' + limit(describe(value));
    } catch (e) {
        return 'R(a value that cannot be shown)';
    }
})
