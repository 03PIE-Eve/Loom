(() => {
  const phases = [...document.querySelectorAll('.step-input')];
  const play = document.querySelector('.play');
  const reduced = matchMedia('(prefers-reduced-motion: reduce)');
  let timer = null;
  let resumeAt = 0;
  function stopPlayback() {
    clearInterval(timer);
    timer = null;
    play.textContent = resumeAt ? '继续分解' : '播放分解';
  }
  function syncMotion() {
    resumeAt = 0;
    stopPlayback();
    play.hidden = reduced.matches;
  }
  play.addEventListener('click', () => {
    if (timer !== null) {
      stopPlayback();
      return;
    }
    let index = resumeAt;
    phases[index].checked = true;
    play.textContent = '暂停分解';
    timer = setInterval(() => {
      index++;
      phases[index].checked = true;
      resumeAt = index;
      if (index === phases.length - 1) {
        resumeAt = 0;
        stopPlayback();
      }
    }, 1250);
  });
  for (const phase of phases) phase.addEventListener('change', () => {
    resumeAt = 0;
    stopPlayback();
  });
  reduced.addEventListener('change', syncMotion);
  document.addEventListener('visibilitychange', () => { if (document.hidden) stopPlayback(); });
  syncMotion();

})();
