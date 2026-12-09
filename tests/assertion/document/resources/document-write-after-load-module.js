// A module script must not wipe a loaded document with document.write().
document.write("<p id='written'>written</p>");
window.moduleWriteDone = true;
