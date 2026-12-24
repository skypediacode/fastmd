// Only files and folders may be dropped on the terminal, and they reach the
// host as File objects for the session under the drop.
(function () {
  var results = [], failures = 0;
  function check(ok, label) {
    if (!ok) failures++;
    results.push((ok ? 'PASS ' : 'FAIL ') + label);
  }
  function send(message) { window.keytestSendToPage(message); }
  var withFiles = [];
  window.chrome.webview.postMessageWithAdditionalObjects = function (message, objects) {
    withFiles.push({ message: message, files: Array.from(objects) });
  };
  function files() {
    var data = new DataTransfer();
    Array.from(arguments).forEach(function (name) { data.items.add(new File(['x'], name)); });
    return data;
  }
  function text(type, value) {
    var data = new DataTransfer();
    data.setData(type, value);
    return data;
  }
  function drag(type, data) {
    var event = new DragEvent(type, { bubbles: true, cancelable: true, dataTransfer: data });
    document.querySelector('.terminal-host.active textarea').dispatchEvent(event);
    return event;
  }
  try {
    send({ type: 'create', id: 1 });
    send({ type: 'create', id: 2 });
    send({ type: 'show', id: 2 });
    window.keytestPosted.length = 0;

    var data = files('a b.txt', 'c.txt');
    check(drag('dragenter', data).defaultPrevented && drag('dragover', data).defaultPrevented,
      'a file drag is accepted');
    check(drag('drop', data).defaultPrevented, 'the browser never handles a file drop');
    check(withFiles.length === 1 && withFiles[0].message.type === 'dropFiles'
      && withFiles[0].message.id === 2, 'one dropFiles message for the visible session');
    check(withFiles.length === 1
      && withFiles[0].files.map(function (f) { return f.name; }).join('|') === 'a b.txt|c.txt',
      'every dropped file is posted, in order');

    send({ type: 'show', id: 1 });
    drag('drop', files('d'));
    check(withFiles.length === 2 && withFiles[1].message.id === 1, 'the target follows the tab');

    withFiles.length = 0;
    [['text/plain', 'rm -rf /\n'], ['text/uri-list', 'https://example.com/']].forEach(function (p) {
      var other = text(p[0], p[1]);
      check(drag('dragover', other).defaultPrevented && drag('drop', other).defaultPrevented,
        p[0] + ' is refused');
    });
    check(withFiles.length === 0 && window.keytestPosted.every(function (m) {
      return m.type !== 'input' && m.type !== 'dropFiles';
    }), 'refused payloads never reach the shell or the host');
  } catch (error) {
    failures++;
    results.push('FAIL ' + error.stack);
  }
  document.getElementById('result').textContent = 'DROPTEST_BEGIN\n' + results.join('\n')
    + '\nDROPTEST_VERDICT ' + (failures ? failures + ' FAILED' : 'ALL PASSED') + '\nDROPTEST_END';
})();
