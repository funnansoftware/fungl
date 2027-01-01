// Keep the accessible tree separate from the drawing surface. Native pointer
// events go straight to SDL, while assistive activation comes through click.
Module['createControlHost'] = function(request) {
    const canvas = Module.canvas;
    const before = document.getElementById('before');
    const after = document.getElementById('after');
    const root = document.getElementById('controls');
    const log = document.getElementById('results');
    const events = new AbortController();
    const options = {signal: events.signal};
    const inside = target => target === canvas || root.contains(target);
    const elements = new Map();
    const nodes = [];
    let transferring = false;

    // Don't send a focus request back into the application just because it
    // published a new focused target or asked the page to take focus.
    function focus(target) {
        transferring = true;
        try {
            target.focus({preventScroll: true});
        } finally {
            transferring = false;
        }
    }

    // SDL listens on window. Keep shortcuts on the page outside the canvas.
    // Forward Shift and releases across the boundary so SDL tracks held keys.
    document.addEventListener('keydown', event => {
        if (!inside(event.target)) {
            const enter = event.shiftKey ? after : before;
            if (event.target === enter && event.key === 'Tab' && !event.repeat &&
                !event.ctrlKey && !event.altKey && !event.metaKey) {
                focus(canvas);
            } else {
                if (event.key !== 'Shift') event.stopPropagation();
                return;
            }
        }
        // SDL owns these sequences, including release, capture and Tab exits.
        // Suppress a second browser activation on a focused button.
        if (['Tab', ' ', 'Enter'].includes(event.key)) event.preventDefault();
    }, options);
    document.addEventListener('keypress', event => {
        if (!inside(event.target)) event.stopPropagation();
    }, options);
    canvas.addEventListener('pointerdown', () => focus(canvas), options);
    document.addEventListener('focusin', event => {
        if (transferring) return;
        if (!inside(event.target) && inside(event.relatedTarget)) request(0, false);
        if (root.contains(event.target)) request(Number(event.target.dataset.id), false);
    }, options);
    root.addEventListener('click', event => {
        if (event.target instanceof HTMLButtonElement && !event.target.disabled) {
            if (!inside(document.activeElement)) focus(event.target);
            request(Number(event.target.dataset.id), true);
        }
    }, options);

    // Role and state values correspond to ui::Role and ui::AccessibleState.
    const roles = ['label', 'button', 'toggle', 'group', 'radiogroup', 'radio'];
    function update(node, width, height) {
        const role = roles[node.role];
        const button = role === 'button' || role === 'toggle' || role === 'radio';
        let element = elements.get(node.id);
        if (!element) {
            element = document.createElement(button ? 'button' : 'span');
            element.dataset.id = node.id;
            if (button) {
                element.type = 'button';
                element.tabIndex = -1;
            }
            if (role === 'radio' || role === 'group' || role === 'radiogroup') {
                element.setAttribute('role', role);
            }
            elements.set(node.id, element);
        }

        function set(name, value) {
            if (element.getAttribute(name) !== value) element.setAttribute(name, value);
        }
        if (role === 'label') {
            if (element.textContent !== node.name) element.textContent = node.name;
        } else {
            set('aria-label', node.name);
        }
        if (button) {
            const disabled = Boolean(node.state & 1);
            if (element.disabled !== disabled) element.disabled = disabled;
        } else if (node.state & 1) {
            set('aria-disabled', 'true');
        } else {
            element.removeAttribute('aria-disabled');
        }
        if (node.state & 4) {
            set(role === 'radio' ? 'aria-checked' : 'aria-pressed', String(Boolean(node.state & 8)));
        }

        // Both examples fill the viewport. Fixed positioning keeps nested
        // items in the same window coordinates as their parent groups.
        element.style.left = 100 * node.left / width + '%';
        element.style.top = 100 * node.top / height + '%';
        element.style.width = 100 * (node.right - node.left) / width + '%';
        element.style.height = 100 * (node.bottom - node.top) / height + '%';
        return element;
    }

    function publish(width, height) {
        const owned = inside(document.activeElement);
        // Reuse controls across refreshes, moving only changed siblings.
        // Rebuilding the subtree would reset the screen reader's place.
        const keep = new Set(nodes.map(node => node.id));
        for (const [id, element] of elements) {
            if (!keep.has(id)) {
                element.remove();
                elements.delete(id);
            }
        }
        const previous = new Map();
        let focused = canvas;
        for (const node of nodes) {
            const element = update(node, width, height);
            const parent = node.parent ? elements.get(node.parent) : root;
            const last = previous.get(parent);
            const next = last ? last.nextElementSibling : parent.firstElementChild;
            if (next !== element) parent.insertBefore(element, next);
            previous.set(parent, element);
            if (node.state & 2) focused = element;
        }
        nodes.length = 0;
        if (owned && focused !== document.activeElement) focus(focused);
    }

    return {
        nodes, publish,
        leave(backward) {
            focus(backward ? before : after);
        },
        announce(message) {
            // A reader may coalesce equal changes to a polite live region.
            // Each explicit save command deserves its own result.
            if (typeof document.ariaNotify === 'function') {
                document.ariaNotify(message, {priority: 'high'});
                return;
            }
            const result = document.createElement('div');
            result.textContent = message;
            log.append(result);
            if (log.childElementCount > 8) log.firstElementChild.remove();
        },
        destroy() {
            events.abort();
            root.replaceChildren();
            log.replaceChildren();
        }
    };
};
