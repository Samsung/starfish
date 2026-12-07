(async function(testRunner) {
  const message = 'A 204 or 205 navigation retains the active page and history';
  const {dp, session} = await testRunner.startBlank(message);
  const url = name => testRunner.url(`resources/nav-retain-${name}`);
  const check = (value, reason) => { if (!value) throw new Error(reason); };
  const loaded = dp.Page.onceLoadEventFired();
  await dp.Page.enable();
  await dp.Page.navigate({url: url('page')});
  await loaded;
  await session.evaluate(`document.body.innerHTML = '<p>retained marker</p>';
    window.sameDocument = document; history.replaceState({retained: true}, '');`);
  const before = (await dp.Page.getNavigationHistory()).result;
  const events = [];
  await dp.Network.enable();
  dp.Network.onRequestWillBeSent(({params}) => events.push(['start', params]));
  dp.Network.onResponseReceived(({params}) => events.push(['response', params]));
  dp.Network.onLoadingFailed(({params}) => events.push(['failed', params]));
  dp.Network.onLoadingFinished(({params}) => events.push(['finished', params]));

  const canceled = [];
  for (const [name, status] of [['204', 204], ['redirect', 205]]) {
    const terminal = dp.Network.onceLoadingFailed(e => e.params.type === 'Document');
    const reply = await dp.Page.navigate({url: url(name)});
    const {params: failure} = await terminal;
    check(reply.result?.errorText === 'net::ERR_ABORTED', 'navigation did not abort');
    check(failure.canceled === true, 'terminal event was not canceled');
    const {requestId} = failure;
    check(events.some(([kind, p]) => kind === 'start' &&
      p.requestId === requestId && p.request.url === url(name)), 'no matching request');
    check(events.some(([kind, p]) => kind === 'response' &&
      p.requestId === requestId && p.response.status === status), 'no matching response');
    const body = await dp.Network.getResponseBody({requestId});
    check(body.error || body.result.body === '',
          `canceled request returned another body's markup: ${body.result?.body}`);
    check(await session.evaluate(`document === window.sameDocument &&
      document.body.textContent === 'retained marker' && history.state.retained &&
      location.href === ${JSON.stringify(url('page'))}`), 'active page changed');
    const after = (await dp.Page.getNavigationHistory()).result;
    check(JSON.stringify(after) === JSON.stringify(before), 'active history changed');
    canceled.push(requestId);
  }

  const completed = dp.Network.onceLoadingFinished();
  await dp.Page.navigate({url: url('next')});
  await completed;
  check(canceled[0] !== canceled[1], 'canceled requests reused an ID');
  for (const id of canceled) {
    const phases = events.filter(([, p]) => p.requestId === id).map(([kind]) => kind);
    check(phases.lastIndexOf('response') < phases.indexOf('failed') &&
      phases.filter(p => p === 'failed' || p === 'finished').join() === 'failed',
      `unexpected terminal sequence: ${phases.join(', ')}`);
  }
  testRunner.log('Both navigations retained the page and had one canceled terminal.');
  testRunner.completeTest();
});
