import { TabbedPane } from './components/TabbedPane';

// The shell calls this hook again when reopening an existing F12 view.
declare const consoleUI: { focusInput(): void };

const title = document.getElementById('title')!;
const tools = new TabbedPane(title, document.body);
const consolePanel = document.getElementById('console-panel')!;
consolePanel.setAttribute('role', 'tabpanel');
consolePanel.setAttribute('aria-label', 'Console');
tools.registerPanel({
    id: 'console',
    title: 'Console',
    icon: 'prompt',
    create: () => consolePanel,
    focus: () => document.getElementById('input')!.focus()
});
title.textContent = '';
document.body.classList.add('devtools');
tools.select('console');
consoleUI.focusInput = () => tools.focusActive();
