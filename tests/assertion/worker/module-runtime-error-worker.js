// Module worker for module-runtime-error-keeps-running.html.
setTimeout(function () { postMessage('alive'); }, 50);
throw new Error('top-level');
