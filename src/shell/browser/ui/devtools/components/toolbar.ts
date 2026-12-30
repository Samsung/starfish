import { html } from 'lit';

const icons = { code: '<>', prompt: '>_' };

export interface Panel {
    id: string;
    title: string;
    icon: keyof typeof icons;
    create(): HTMLElement;
    focus(): void;
    view?: HTMLElement;
}

function icon(name: keyof typeof icons) {
    return html`<span class="icon" aria-hidden="true">${icons[name]}</span>`;
}

function tabButton(panel: Panel, active: boolean, select: (panel: Panel) => void) {
    return html`<button role="tab" aria-selected=${String(active)}
        aria-controls=${panel.id + '-panel'}
        data-panel=${panel.id} @click=${() => select(panel)}>
        ${icon(panel.icon)}${panel.title}
    </button>`;
}

export function toolbar(panels: Panel[], active: Panel, select: (panel: Panel) => void) {
    return html`<div role="tablist" aria-label="Developer tools">
        ${panels.map(panel => tabButton(panel, panel === active, select))}
    </div>`;
}
