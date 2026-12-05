// The microtask checkpoint in "clean up after running script" runs before
// "execute the script element" restores currentScript, so microtasks queued
// by this script still observe it as the current script.
{
  const script = document.currentScript;
  Promise.resolve().then(() => {
    console.assert(document.currentScript === script,
                   `${script.id}: currentScript is kept in its microtasks`);
    done();
  });
}
