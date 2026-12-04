// Follows a page load through Network events, reads the document's body,
// then blocks the page's script and sees the load report it as failed.
(async function(/** @type {import('test_runner').TestRunner} */ testRunner) {
  const {dp, session} = await testRunner.startBlank(
      'Tests Network request events, headers, bodies and blocking');
  await dp.Page.enable();
  await dp.Network.enable();
  await dp.Network.setExtraHTTPHeaders({headers: {'X-Test': 'yes'}});
  await dp.Network.setCacheDisabled({cacheDisabled: true});
  await dp.Network.setUserAgentOverride({userAgent: 'NetworkUA/1.0'});

  const name = url => url.split('/').pop();
  const events = [];
  let documentRequest;
  dp.Network.onRequestWillBeSent(({params}) => {
    events.push(`request ${name(params.request.url)} ` +
                `X-Test=${params.request.headers['X-Test']}`);
    if (params.type === 'Document')
      documentRequest = params.requestId;
  });
  dp.Network.onResponseReceived(({params}) => events.push(
      `response ${name(params.response.url)} ${params.response.status} ` +
      `${params.type}`));
  dp.Network.onLoadingFailed(
      ({params}) => events.push(`failed ${params.errorText}`));

  let loaded = dp.Page.onceLoadEventFired();
  await dp.Page.navigate({url: testRunner.url('resources/network-page.html')});
  await loaded;
  testRunner.log(`script ran: ${await session.evaluate('window.scriptRan')}`);
  const {body} =
      (await dp.Network.getResponseBody({requestId: documentRequest})).result;
  testRunner.log(`document body has the title: ${
      body.includes('<title>network page</title>')}`);

  await dp.Network.setBlockedURLs({urls: ['*network-script*']});
  loaded = dp.Page.onceLoadEventFired();
  await dp.Page.reload();
  await loaded;
  testRunner.log(`script ran after blocking: ${
      await session.evaluate('String(window.scriptRan)')}`);
  await dp.Network.setBlockedURLs({urls: []});

  for (const line of events)
    testRunner.log(line);
  const sent = dp.Network.onceRequestWillBeSent(e => e.params.type === 'XHR');
  const finishedRequests = new Set();
  dp.Network.onLoadingFinished(({params}) => finishedRequests.add(params.requestId));
  await session.evaluateAsync(() => new Promise(resolve => {
    const xhr = new XMLHttpRequest();
    xhr.open('POST', 'network-script.js?xhr');
    xhr.onloadend = () => resolve();
    xhr.send('local +&=%');
  }));
  const {requestId, request} = (await sent).params;
  const {postData} = (await dp.Network.getRequestPostData({requestId})).result;
  const contentType = Object.entries(request.headers)
      .find(([name]) => name.toLowerCase() === 'content-type')[1];
  testRunner.log(`XHR: ${request.method} ${contentType} ${postData}`);
  testRunner.log(`XHR completion matches request: ${finishedRequests.has(requestId)}`);

  const submissions = [];
  dp.Network.onRequestWillBeSent(({params}) => {
    if (params.request.method === 'POST' && params.request.url.endsWith('?form'))
      submissions.push(params.request);
  });
  const navigated = dp.Network.onceRequestWillBeSent(({params}) =>
      params.type === 'Document' && params.request.method === 'POST');
  await session.evaluate(() => {
    const button = document.querySelector('button');
    button.value = 'go';
    button.click();
  });
  await navigated;
  testRunner.log(`Form POSTs: ${submissions.length}`);
  testRunner.log(`Form body: ${submissions[0].postData}`);
  await dp.Network.clearBrowserCache();
  await dp.Network.disable();
  testRunner.completeTest();
});
