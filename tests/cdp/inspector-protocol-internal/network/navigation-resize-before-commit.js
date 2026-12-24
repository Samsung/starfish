(async function(testRunner) {
  const {dp, session} = await testRunner.startBlank(
      'A pending navigation uses the viewport at commit');
  const resize = (width, height) => dp.Emulation.setDeviceMetricsOverride(
      {width, height, deviceScaleFactor: 1, mobile: false});
  await dp.Page.enable();
  await dp.Network.enable();
  await resize(1, 1);
  const url = testRunner.url('resources/nav-resize');
  const requested = dp.Network.onceRequestWillBeSent(e => e.params.request.url === url);
  const loaded = dp.Page.onceLoadEventFired();
  const navigation = dp.Page.navigate({url});
  await requested;
  await resize(1920, 1080);
  await navigation;
  await loaded;
  testRunner.log(await session.evaluate('window.initialSize.join("x")'));
  testRunner.completeTest();
});
