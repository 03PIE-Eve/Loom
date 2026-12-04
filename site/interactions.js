(() => {
  const menu = document.querySelector('.mobile-menu');
  if (menu) {
    menu.addEventListener('click', (event) => {
      if (event.target.closest('a')) menu.open = false;
    });
    menu.addEventListener('keydown', (event) => {
      if (event.key !== 'Escape' || !menu.open) return;
      menu.open = false;
      menu.querySelector('summary').focus();
    });
  }

  const tour = document.querySelector('[data-tour]');
  if (tour) {
    const tabList = tour.querySelector('[data-tour-tabs]');
    const tabs = Array.from(tour.querySelectorAll('[data-tour-tab]'));
    const panels = Array.from(tour.querySelectorAll('[data-tour-panel]'));
    tabList.setAttribute('role', 'tablist');
    tabList.setAttribute('aria-label', '工作台导览');

    const select = (index) => {
      tabs.forEach((tab, position) => {
        const active = position === index;
        tab.setAttribute('aria-selected', String(active));
        tab.tabIndex = active ? 0 : -1;
        panels[position].hidden = !active;
      });
    };

    tabs.forEach((tab, index) => {
      const panel = panels[index];
      tab.setAttribute('role', 'tab');
      tab.setAttribute('aria-controls', panel.id);
      panel.setAttribute('role', 'tabpanel');
      panel.setAttribute('aria-labelledby', tab.id);
      tab.addEventListener('click', () => select(index));
      tab.addEventListener('keydown', (event) => {
        let next;
        switch (event.key) {
          case 'ArrowLeft':
            next = (index + tabs.length - 1) % tabs.length;
            break;
          case 'ArrowRight':
            next = (index + 1) % tabs.length;
            break;
          case 'Home':
            next = 0;
            break;
          case 'End':
            next = tabs.length - 1;
            break;
          default:
            return;
        }
        event.preventDefault();
        select(next);
        tabs[next].focus();
      });
    });
    select(0);
    tabList.hidden = false;
  }

  const copy = document.querySelector('[data-copy-sdk]');
  const example = document.querySelector('#sdk-example');
  const status = document.querySelector('[data-copy-status]');
  if (!copy || !example || !status) return;

  let reset;
  copy.hidden = false;
  copy.addEventListener('click', async () => {
    clearTimeout(reset);
    try {
      await navigator.clipboard.writeText(example.textContent);
      copy.textContent = '已复制';
      status.textContent = '已复制 CMake 示例。';
    } catch {
      const range = document.createRange();
      range.selectNodeContents(example);
      const selection = window.getSelection();
      selection.removeAllRanges();
      selection.addRange(range);
      copy.textContent = '已选中示例';
      status.textContent = '已选中 CMake 示例，可用系统快捷键复制。';
    }
    reset = setTimeout(() => { copy.textContent = '复制示例'; }, 2800);
  });
})();
