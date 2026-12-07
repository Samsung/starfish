# Internal CDP test rationale

Add a row when introducing or extending an internal test to cover a protocol
behavior that is not checked by the pinned Blink suite. Name the closest Blink
test, explain what it misses, and record the Chrome version and result for the
same test and expected output. Do not use the table as a test list.

| Internal test | Closest Blink test and what it checks | What the internal test adds | Chrome verification |
|---|---|---|---|
| [`dom/dom-node-path-exposure.js`](dom/dom-node-path-exposure.js) | `dom/dom-node-push-by-path-to-frontend.js` loads the entire tree before looking up nodes by path. | With no document request, the command returns no usable frontend node ID. With a shallow tree, the missing nodes arrive in `DOM.setChildNodes` before the command returns a usable ID for an element inside an iframe. | Chrome `155.0.8059.79` headless: both scripts matched their original expected output via CDP. |
| [`network/navigation-no-content-retains-page.js`](network/navigation-no-content-retains-page.js) | `network/navigation-204-loading-failed.js` checks the 204 response and that it fails; `page/navigate-204.js` checks the Page command result. | An existing document and its history survive 204 and redirect-to-205. Each attempt has one canceled terminal event under the same ID and cannot retrieve the retained page's body. | Chrome `155.0.8059.79` headless: standard fixture server and Node CDP adapter matched the expected output. |
| [`network/network-idle-after-toggle.js`](network/network-idle-after-toggle.js) | `page/lifecycle-network-idle0.js` checks for idle after an intercepted navigation abort. | A completed HTTP document reaches idle even if Network was disabled and re-enabled after headers and before EOF. | Chrome `155.0.8059.79` headless: standard fixture server and Node CDP adapter matched the expected output. |
