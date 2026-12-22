// The console panel of `Starfish browser`.
//
// The shell owns the log of every tab; this page draws the copy of the
// active tab's log it is sent and turns the input line into commands. The
// messages in both directions are listed in
// src/shell/browser/BrowserConsoleChannel.h and must match it:
//
//   to the shell   shell.evaluate(source), shell.clearConsole(),
//                  shell.closeConsole()
//   from the shell consoleUI.reset(entries),
//                  consoleUI.append(entries, keptCount),
//                  consoleUI.focusInput()
//
// An entry is { kind, text }; kind is one of "log", "info", "warning",
// "error", "input", "result" and "exception".
var consoleUI = (function() {
    var kMaxHistory = 200;
    // What a line of each kind starts with, where it is not the text alone.
    var kPrefixes = {
        input: '> ',
        result: '< ',
        exception: '< '
    };

    var log = document.getElementById('log');
    var input = document.getElementById('input');

    // The lines run so far, oldest first. The panel is one for all tabs,
    // so every tab sees the same lines here.
    var lines = [];
    // The history line shown in the input, lines.length for the line
    // being typed.
    var historyPosition = 0;
    // The line being typed, kept while a history line is shown.
    var draft = '';

    // A shell function takes exactly one string.
    function send(command, argument) {
        shell[command](argument === undefined ? '' : String(argument));
    }

    function isScrolledToEnd() {
        return log.scrollTop + log.clientHeight >= log.scrollHeight - 4;
    }

    function addEntries(entries, keptCount) {
        // New entries are followed only while the end is in view, so that
        // reading further up is not interrupted.
        var follows = isScrolledToEnd();
        for (var i = 0; i < entries.length; i++) {
            var element = document.createElement('div');
            element.className = 'entry ' + entries[i].kind;
            element.textContent =
                (kPrefixes[entries[i].kind] || '') + entries[i].text;
            log.appendChild(element);
        }
        // The shell bounds the log; what it dropped goes here too.
        while (log.children.length > keptCount) {
            log.removeChild(log.firstChild);
        }
        if (follows) {
            log.scrollTop = log.scrollHeight;
        }
    }

    function showHistory(position) {
        if (position < 0 || position > lines.length) {
            return;
        }
        if (historyPosition === lines.length) {
            draft = input.value;
        }
        historyPosition = position;
        input.value = position === lines.length ? draft : lines[position];
    }

    function run() {
        var source = input.value;
        if (!source.trim()) {
            return;
        }
        if (lines[lines.length - 1] !== source) {
            lines.push(source);
            if (lines.length > kMaxHistory) {
                lines.shift();
            }
        }
        historyPosition = lines.length;
        draft = '';
        input.value = '';
        // The line and its result come back as entries.
        log.scrollTop = log.scrollHeight;
        send('evaluate', source);
    }

    input.addEventListener('keydown', function(event) {
        if (event.key === 'Enter') {
            run();
        } else if (event.key === 'ArrowUp') {
            showHistory(historyPosition - 1);
            event.preventDefault();
        } else if (event.key === 'ArrowDown') {
            showHistory(historyPosition + 1);
            event.preventDefault();
        }
    });
    document.getElementById('clear').addEventListener('click', function() {
        send('clearConsole');
    });
    document.getElementById('close').addEventListener('click', function() {
        send('closeConsole');
    });

    return {
        reset: function(entries) {
            while (log.firstChild) {
                log.removeChild(log.firstChild);
            }
            addEntries(entries, entries.length);
            log.scrollTop = log.scrollHeight;
        },

        append: function(entries, keptCount) {
            addEntries(entries, keptCount);
        },

        focusInput: function() {
            input.focus();
        }
    };
})();
