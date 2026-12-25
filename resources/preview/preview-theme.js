(function () {
  try {
    var q = new URLSearchParams(location.search);
    var dark = q.get('theme') === 'dark';
    document.documentElement.setAttribute('data-theme', dark ? 'dark' : 'light');
    var fs = parseInt(q.get('fs') || '17', 10);
    if (fs > 0) document.documentElement.style.setProperty('--fs', fs + 'px');
  } catch (e) {}
})();
