// Link activation in the real preview shell: what the page posts for clicks,
// middle clicks, hover and the context menu, and which anchors it scrolls to by
// itself. What the host does with a link is covered by LinkNavigationTest.
(async function () {
  var results = [], failures = 0;
  function expect(ok, name, detail) {
    if (!ok) failures++;
    results.push((ok ? 'PASS  ' : 'FAIL  ') + name + (ok || detail === undefined ? '' : ' -- ' + detail));
  }

  var rendered = new Promise(function (resolve) {
    var push = window.__posted.push.bind(window.__posted);
    window.__posted.push = function (m) {
      push(m);
      if (m.type === 'rendered') resolve();
      return this.length;
    };
  });
  var tall = '<div style="height:3000px"></div>';
  window.__send({ type: 'content', seq: 1, html:
    '<p><a id="rel" href="notes.md">x</a> <a id="up" href="../a%20b.md#li%C3%AAn">x</a> ' +
    '<a id="win" href="C:%5Cdocs%5Ca.md">x</a> <a id="web" href="https://example.com/">x</a> ' +
    '<a id="nested" href="b.md"><strong id="inner">x</strong></a> <a id="nohref">x</a></p>' +
    '<p><a id="toViet" href="#li%C3%AAn-k%E1%BA%BFt">x</a> <a id="toName" href="#spot">x</a> ' +
    '<a id="toMissing" href="#missing">x</a> <a id="toOdd" href="#a%22b">x</a></p>' +
    '<p id="plain">plain</p>' + tall +
    '<h2 id="liên-kết">Liên kết</h2>' + tall + '<p><a name="spot"></a>spot</p>' + tall });
  await rendered;

  function byId(id) { return document.getElementById(id); }
  function fire(id, type, init) {
    window.__posted.length = 0;
    var ev = new MouseEvent(type, Object.assign({ bubbles: true, cancelable: true, view: window }, init));
    byId(id).dispatchEvent(ev);
    return ev;
  }
  function posted(type) { return window.__posted.filter(function (m) { return m.type === type; }); }
  function only(type, href, name) {
    var links = posted(type);
    expect(links.length === 1 && links[0].href === href, name, JSON.stringify(window.__posted));
  }

  [['rel', 'notes.md'], ['up', '../a%20b.md#li%C3%AAn'], ['win', 'C:%5Cdocs%5Ca.md'],
   ['web', 'https://example.com/'], ['inner', 'b.md']].forEach(function (c) {
    var ev = fire(c[0], 'click', { button: 0 });
    only('openLink', c[1], 'click posts the authored href: ' + c[1]);
    expect(ev.defaultPrevented, 'click never navigates the shell: ' + c[1]);
  });
  fire('rel', 'click', { button: 0, ctrlKey: true });
  only('openLink', 'notes.md', 'Ctrl+click is the same link');
  var middle = fire('rel', 'auxclick', { button: 1 });
  only('openLink', 'notes.md', 'middle click follows the link once');
  expect(middle.defaultPrevented, 'middle click opens no window');
  fire('rel', 'auxclick', { button: 2 });
  expect(posted('openLink').length === 0, 'right click follows nothing');
  fire('nohref', 'click', { button: 0 });
  expect(posted('openLink').length === 0, 'an anchor without href follows nothing');

  function anchor(id, target, name) {
    window.scrollTo(0, 0);
    fire(id, 'click', { button: 0 });
    var top = target.getBoundingClientRect().top;
    expect(window.scrollY > 0 && Math.abs(top) < 60, name, 'top ' + top);
    expect(posted('openLink').length === 0 && posted('focusEditor').length === 1,
      name + ' stays in the page', JSON.stringify(window.__posted));
  }
  anchor('toViet', byId('liên-kết'), 'percent-encoded heading anchor');
  anchor('toName', document.querySelector('[name="spot"]'), 'named anchor');
  window.scrollTo(0, 0);
  fire('toMissing', 'click', { button: 0 });
  only('openLink', '#missing', 'an unknown anchor is left to the host');
  fire('toOdd', 'click', { button: 0 });
  only('openLink', '#a%22b', 'a quote in an anchor does not break the lookup');

  fire('up', 'mouseover', {});
  only('linkHover', '../a%20b.md#li%C3%AAn', 'hover posts the authored href');
  fire('up', 'mouseout', { relatedTarget: byId('plain') });
  only('linkHover', '', 'leaving clears the hover');

  fire('inner', 'contextmenu', { button: 2 });
  expect(posted('contextMenu').length === 1 && posted('contextMenu')[0].linkHref === 'b.md',
    'context menu carries the link', JSON.stringify(window.__posted));
  fire('plain', 'contextmenu', { button: 2 });
  expect(posted('contextMenu').length === 1 && posted('contextMenu')[0].linkHref === '',
    'context menu off a link carries none', JSON.stringify(window.__posted));

  var out = document.createElement('pre');
  out.textContent = 'LINKTEST_BEGIN\n' + results.join('\n') + '\nLINKTEST_VERDICT ' +
    (failures ? failures + ' FAILED' : 'ALL PASSED') + '\nLINKTEST_END';
  document.body.appendChild(out);
})();
