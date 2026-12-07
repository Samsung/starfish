(async function(testRunner) {
  const {dp} = await testRunner.startBlank(
      'A main document can reach network idle after Network is toggled');
  await dp.Page.enable();
  await dp.Page.setLifecycleEventsEnabled({enabled: true});
  await dp.Network.enable();
  for (const mode of ['control', 'reenabled']) {
    const url = testRunner.url(`resources/nav-idle-delayed?mode=${mode}`);
    const response = dp.Network.onceResponseReceived(e => e.params.response.url === url);
    const navigating = dp.Page.navigate({url});
    const {params: {loaderId}} = await response;
    const idle = dp.Page.onceLifecycleEvent(
        e => e.params.loaderId === loaderId && e.params.name === 'networkIdle');
    if (mode !== 'control') {
      await dp.Network.disable();
      await dp.Network.enable();
    }
    await navigating;
    await idle;
    testRunner.log(`${mode}: network idle`);
  }
  testRunner.completeTest();
});
