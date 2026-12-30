import { render } from 'lit';
import { toolbar, Panel } from './toolbar';

export class TabbedPane {
    constructor(private tabs: HTMLElement, private container: HTMLElement) {}

    private panels = new Map<string, Panel>();
    private active?: Panel;

    registerPanel(panel: Panel) {
        if (this.panels.has(panel.id)) {
            throw new Error('Duplicate panel: ' + panel.id);
        }
        this.panels.set(panel.id, panel);
        if (this.active) {
            this.drawTabs();
        }
    }

    private drawTabs() {
        render(toolbar([...this.panels.values()], this.active!,
            panel => this.select(panel.id)), this.tabs);
    }

    select(id: string) {
        const panel = this.panels.get(id);
        if (!panel) {
            throw new Error('Unknown panel: ' + id);
        }
        if (!panel.view) {
            panel.view = panel.create();
            if (!panel.view.isConnected) {
                this.container.appendChild(panel.view);
            }
        }
        if (this.active && this.active !== panel) {
            this.active.view!.style.display = 'none';
        }
        this.active = panel;
        panel.view.style.display = '';
        this.drawTabs();
        this.focusActive();
    }

    focusActive() {
        this.active?.focus();
    }
}
