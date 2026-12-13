// The docs site's search over search.json, ranked as Lantern's database
// search ranks (a contiguous match beats a scattered one, a name beats a
// brief, the kinds the project's vocabulary boosts first). A query of
// several words is also matched word by word, without the words a question
// is made of ("how do I"), against names, briefs and a manual page's
// headings and opening, so a question finds the page that answers it.
(function () {
  "use strict";
  var root = window.DOC_ROOT || "";
  var input = document.getElementById("search");
  var list = document.getElementById("results");
  var index = null;
  var active = -1;

  // A whole query against a text: a contiguous match first (at a word's
  // start, the whole text), else the query's letters in order where every
  // jump lands on a word's start ("bh" finds "Beast Hunt", "dragon" does
  // not find "Draught (one dose)").
  function score(query, text) {
    if (!query) return 1;
    var q = query.toLowerCase(), t = text.toLowerCase();
    var at = t.indexOf(q);
    if (at >= 0) {
      var s = 1000 - Math.min(at, 200) - Math.min(t.length, 200) / 4;
      if (at === 0 || !/[a-z0-9]/.test(t[at - 1])) s += 300;
      if (t.length === q.length) s += 500;
      return s;
    }
    var s2 = 0, ti = 0;
    for (var i = 0; i < q.length; i++) {
      if (q[i] === " ") continue;
      var found = t.indexOf(q[i], ti);
      if (found < 0) return 0;
      var start = found === 0 || !/[a-z0-9]/.test(t[found - 1]);
      if (found !== ti && !start) return 0;
      s2 += found === ti ? 8 : 2;
      if (start) s2 += 6;
      ti = found + 1;
    }
    return Math.max(1, s2);
  }

  // One word of a longer query against a text: at a word's start, or (a
  // word of four letters or more) anywhere.
  function wordScore(w, text) {
    if (!text) return 0;
    var t = text.toLowerCase(), at = -1, from = 0;
    while ((at = t.indexOf(w, from)) >= 0) {
      if (at === 0 || !/[a-z0-9]/.test(t[at - 1])) {
        var end = at + w.length;
        return end === t.length || !/[a-z0-9]/.test(t[end]) ? 150 : 100;
      }
      from = at + 1;
    }
    return w.length >= 4 && t.indexOf(w) >= 0 ? 40 : 0;
  }

  // Words a question is made of that say nothing of what it is about.
  var stop = {};
  ("a an the of to in on for and or is are was be do does did how i my me what who whom where when which why can " +
   "could with by it its as at from you your there this that get make use about into than so if").split(" ")
    .forEach(function (w) { stop[w] = true; });

  var boost = {{boost}};

  function search(query) {
    var all = query.toLowerCase().split(/\s+/).filter(Boolean);
    var words = all.filter(function (w) { return !stop[w]; });
    if (!words.length) words = all;
    var need = words.length <= 2 ? words.length : Math.ceil(words.length * 0.6);
    var out = [];
    for (var i = 0; i < index.length; i++) {
      var e = index[i];
      // The whole query as typed, against the name.
      var s = Math.max(score(query, e.n) * 4, score(query, e.d) * 4);
      if (!s && query.length >= 3 && score(query, e.b) > 900) s = 300;
      // Its words, each against the name, the brief and a page's text.
      if (words.length > 1 || !s) {
        var hit = 0, sum = 0;
        for (var w = 0; w < words.length; w++) {
          var best = Math.max(wordScore(words[w], e.d) * 3, wordScore(words[w], e.n) * 3,
            wordScore(words[w], e.b), wordScore(words[w], e.t) * 0.6);
          if (best > 0) { hit++; sum += best; }
        }
        // A question is answered by a manual page more often than by a thing's entry.
        if (hit >= need) s = Math.max(s, sum * hit / words.length * (e.c === "page" ? 1.6 : 1));
      }
      if (!s) continue;
      s += boost[e.c] || 0;
      if (!e.b) s -= 100;
      out.push([s, e]);
    }
    out.sort(function (a, b) { return b[0] - a[0]; });
    return out.slice(0, 40).map(function (p) { return p[1]; });
  }

  function escapeHtml(s) {
    return s.replace(/[&<>"]/g, function (c) { return { "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[c]; });
  }

  function render(results, query) {
    active = -1;
    if (!results.length) {
      list.innerHTML = '<li class="empty">Nothing matches \u201c' + escapeHtml(query) +
        '\u201d. Try fewer words, or another word for the same thing.</li>';
      list.hidden = false;
      return;
    }
    list.innerHTML = results.map(function (e) {
      return '<li><a href="' + root + e.p + '">' + (e.m ? '<img src="' + root + escapeHtml(e.m) + '" alt="">' : "") +
        '<span class="kind">' + escapeHtml(e.k) + "</span>" + escapeHtml(e.d) +
        (e.b ? '<span class="brief">' + escapeHtml(e.b) + "</span>" : "") + "</a></li>";
    }).join("");
    list.hidden = results.length === 0;
  }

  function load(then) {
    if (index) return then();
    fetch(root + "search.json").then(function (r) { return r.json(); }).then(function (data) { index = data; then(); })
      .catch(function () { index = []; then(); });
  }

  input.addEventListener("input", function () {
    var q = input.value.trim();
    if (!q) { list.hidden = true; return; }
    load(function () { render(search(q), q); });
  });
  input.addEventListener("keydown", function (ev) {
    var items = list.querySelectorAll("li");
    if (ev.key === "ArrowDown" || ev.key === "ArrowUp") {
      if (!items.length) return;
      ev.preventDefault();
      if (active >= 0) items[active].classList.remove("active");
      active = (active + (ev.key === "ArrowDown" ? 1 : items.length - 1)) % items.length;
      items[active].classList.add("active");
      items[active].scrollIntoView({ block: "nearest" });
    } else if (ev.key === "Enter") {
      var pick = items[Math.max(active, 0)];
      var to = pick && pick.querySelector("a");
      if (to) window.location.href = to.href;
    } else if (ev.key === "Escape") {
      list.hidden = true;
      input.blur();
    }
  });
  document.addEventListener("keydown", function (ev) {
    if (ev.key === "/" && document.activeElement !== input) { ev.preventDefault(); input.focus(); }
  });
  document.addEventListener("click", function (ev) {
    if (!list.contains(ev.target) && ev.target !== input) list.hidden = true;
  });
})();
