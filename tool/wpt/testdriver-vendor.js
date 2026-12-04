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
})();
