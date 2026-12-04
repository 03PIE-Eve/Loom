(() => {
  const motion = window.matchMedia('(prefers-reduced-motion: reduce)');
  const masthead = document.querySelector('.masthead');
  if (masthead) {
    const updateMasthead = () => masthead.toggleAttribute('data-scrolled', window.scrollY > 104);
    updateMasthead();
    window.addEventListener('scroll', updateMasthead, { passive: true });
  }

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

  for (const play of document.querySelectorAll('[data-demo-play]')) {
    const scene = play.closest('[data-motion-scene]');
    if (!scene) continue;
    const matchMotion = () => { play.hidden = motion.matches; };
    matchMotion();
    motion.addEventListener('change', matchMotion);
    play.addEventListener('click', () => {
      scene.removeAttribute('data-motion-visible');
      requestAnimationFrame(() => requestAnimationFrame(() => scene.setAttribute('data-motion-visible', '')));
    });
  }

  if ('IntersectionObserver' in window) {
    const running = new Set();
    const observer = new IntersectionObserver((entries) => {
      for (const entry of entries) {
        if (!entry.isIntersecting) continue;
        const element = entry.target;
        observer.unobserve(element);
        if (element.hasAttribute('data-motion-scene')) element.setAttribute('data-motion-visible', '');
        if (motion.matches || typeof element.animate !== 'function') continue;

        const animation = element.animate(
          [{ opacity: 0.65, transform: 'translateY(12px)' }, { opacity: 1, transform: 'none' }],
          { duration: 520, easing: 'cubic-bezier(0.2, 0.68, 0.28, 1)' }
        );
        running.add(animation);
        animation.finished.then(() => running.delete(animation), () => running.delete(animation));
      }
    }, { rootMargin: '0px 0px -44px 0px', threshold: 0.1 });

    for (const section of document.querySelectorAll('[data-reveal], [data-motion-scene]')) observer.observe(section);
    motion.addEventListener('change', () => {
      if (motion.matches) for (const animation of running) animation.cancel();
    });
  }

  const copy = document.querySelector('[data-copy-sdk]');
  const example = document.getElementById('sdk-example');
  const status = document.querySelector('[data-copy-status]');
  if (!copy || !example || !status) return;

  let resetFeedback;
  copy.hidden = false;
  copy.addEventListener('click', async () => {
    clearTimeout(resetFeedback);
    try {
      await navigator.clipboard.writeText(example.textContent);
      copy.textContent = '已复制';
      status.textContent = '构建示例已复制到剪贴板。';
    } catch {
      const range = document.createRange();
      range.selectNodeContents(example);
      const selection = window.getSelection();
      selection.removeAllRanges();
      selection.addRange(range);
      copy.textContent = '已选中，请手动复制';
      status.textContent = '已选中构建示例，可用系统快捷键复制。';
    }
    resetFeedback = setTimeout(() => { copy.textContent = '复制示例'; }, 3200);
  });
})();
