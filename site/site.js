// The docs site's reading aids, all optional (a page reads the same without
// them): a link's preview on hover (its kind, name and brief, from
// search.json), a filter over long tables, the previous and next page of
// the page's section (the sidebar's order), and the sidebar as a menu on a
// narrow screen.
(function () {
  "use strict";
  var root = window.DOC_ROOT || "";
  var base = new URL(root, window.location.href).href;

  // ---- on a phone, the search box's placeholder without the keyboard hint ----
  var box = document.getElementById("search");
  if (box && window.matchMedia && window.matchMedia("(max-width: 760px)").matches) box.placeholder = "Search";

  // ---- the sidebar as a menu ----
  var menu = document.querySelector(".top .menu");
  var side = document.getElementById("side");
  if (menu && side) {
    menu.addEventListener("click", function () {
      var open = document.body.classList.toggle("menu-open");
      menu.setAttribute("aria-expanded", open ? "true" : "false");
    });
  }

  // ---- a page outside the sidebar (an entry): the index page its trail leads to stands for it ----
  if (side && !side.querySelector("a.current")) {
    var trail = document.querySelectorAll(".crumbs a");
    for (var c = trail.length - 1; c > 0; c--) {
      var to = trail[c].getAttribute("href").split("#")[0], links = side.querySelectorAll("a");
      for (var l = 0; l < links.length; l++) {
        if (links[l].getAttribute("href") === to) { links[l].classList.add("parent"); c = 0; break; }
      }
    }
  }

  // ---- the sidebar's sections, folded: the current page's open, and the others as the reader left them ----
  var store = { get: function (k) { try { return window.localStorage.getItem(k); } catch (e) { return null; } },
                set: function (k, v) { try { window.localStorage.setItem(k, v); } catch (e) { /* no storage */ } } };
  if (side) {
    var heads = side.querySelectorAll(":scope > h2");
    for (var h = 0; h < heads.length; h++) {
      var head = heads[h], fold = document.createElement("details"), summary = document.createElement("summary");
      summary.textContent = head.textContent;
      fold.appendChild(summary);
      while (head.nextElementSibling && head.nextElementSibling.tagName === "A") fold.appendChild(head.nextElementSibling);
      var key = "lantern.side." + head.textContent;
      var remembered = store.get(key);
      // Open: the current page's section; on a page outside the sidebar (home), the first section; else as left.
      var here = fold.querySelector("a.current, a.parent");
      fold.open = !!here || remembered === "open" || (remembered === null && h === 0 && !side.querySelector("a.current, a.parent"));
      // Remember the reader's own clicks only (opening the current page's section is not a choice).
      (function (f, k, sm) {
        sm.addEventListener("click", function () { setTimeout(function () { store.set(k, f.open ? "open" : "closed"); }, 0); });
      })(fold, key, summary);
      head.replaceWith(fold);
    }
  }

  // ---- previous and next: the sidebar's links of the current page's section ----
  var pager = document.querySelector(".pager");
  var current = side && side.querySelector("a.current");
  if (pager && current) {
    var group = [], node = current;
    while (node.previousElementSibling && node.previousElementSibling.tagName === "A") node = node.previousElementSibling;
    for (; node && node.tagName === "A"; node = node.nextElementSibling) group.push(node);
    var at = group.indexOf(current);
    var prev = group[at - 1], next = group[at + 1], prevLabel = "Previous", nextLabel = "Next";
    // At a section's end, on into the next section (and back into the one before), as a book reads.
    var fold = current.closest("details");
    var across = function (sib, last) {
      for (var d = sib; d; d = last ? d.previousElementSibling : d.nextElementSibling) {
        var links = d.tagName === "DETAILS" ? d.querySelectorAll(":scope > a") : [];
        if (links.length) return { link: links[last ? links.length - 1 : 0], title: d.querySelector("summary").textContent };
      }
      return null;
    };
    if (!next && fold) {
      var after = across(fold.nextElementSibling, false);
      if (after) { next = after.link; nextLabel = "Next: " + after.title; }
    }
    if (!prev && fold) {
      var before = across(fold.previousElementSibling, true);
      if (before) { prev = before.link; prevLabel = "Previous: " + before.title; }
    }
    var html = "";
    if (prev) html += '<a class="prev" href="' + prev.getAttribute("href") + '"><span>' + prevLabel + "</span>" + prev.innerHTML + "</a>";
    if (next) html += '<a class="next" href="' + next.getAttribute("href") + '"><span>' + nextLabel + "</span>" + next.innerHTML + "</a>";
    if (html) { pager.innerHTML = html; pager.hidden = false; }
  }
  // The current page in view in a long sidebar (the sidebar scrolls, not the page).
  var marked = current || (side && side.querySelector("a.parent"));
  if (marked && side.scrollHeight > side.clientHeight) side.scrollTop = marked.offsetTop - side.offsetTop - side.clientHeight / 2;

  // ---- the contents box: on a narrow screen, folded under the page's title ----
  // (and back beside it when the window grows).
  var toc = document.querySelector(".toc");
  if (toc && window.matchMedia) {
    var narrow = window.matchMedia("(max-width: 1180px)"), home = toc.parentNode, after = toc.nextSibling;
    var place = function () {
      var title = document.querySelector("article h1"), box = toc.querySelector("details");
      if (narrow.matches && title) {
        title.insertAdjacentElement("afterend", toc);
        if (box) box.open = false;
      } else if (!narrow.matches) {
        home.insertBefore(toc, after);
        if (box) box.open = true;
      }
    };
    if (narrow.matches) place();
    if (narrow.addEventListener) narrow.addEventListener("change", place);
  }

  // ---- the page's picture: a wide one (an illustration) is a banner, not a float ----
  var picture = document.querySelector("article h1 + p > img:only-child");
  if (picture) {
    var mark = function () { if (picture.naturalWidth > 1.6 * picture.naturalHeight) picture.classList.add("wide"); };
    if (picture.complete) mark(); else picture.addEventListener("load", mark);
  }

  // ---- a filter over long tables ----
  var tables = document.querySelectorAll("article table");
  for (var t = 0; t < tables.length; t++) addFilter(tables[t]);
  function addFilter(table) {
    var rows = table.tBodies.length ? table.tBodies[0].rows : [];
    if (rows.length < 12) return;
    var box = document.createElement("input");
    box.type = "search";
    box.className = "filter";
    box.placeholder = "Filter " + rows.length + " rows";
    box.setAttribute("aria-label", "Filter the table's rows");
    var count = document.createElement("span");
    count.className = "filter-count";
    var wrap = table.parentNode.classList.contains("table-wrap") ? table.parentNode : table;
    wrap.parentNode.insertBefore(box, wrap);
    box.insertAdjacentElement("afterend", count);
    box.addEventListener("input", function () {
      var words = box.value.toLowerCase().split(/\s+/).filter(Boolean), shown = 0;
      for (var r = 0; r < rows.length; r++) {
        var text = rows[r].textContent.toLowerCase(), hit = true;
        for (var w = 0; w < words.length; w++) if (text.indexOf(words[w]) < 0) { hit = false; break; }
        rows[r].hidden = !hit;
        if (hit) shown++;
      }
      count.textContent = words.length ? shown + " of " + rows.length : "";
    });
  }

  // ---- link previews ----
  var card = document.querySelector(".preview");
  var byPath = null, loading = false, timer = 0, shownFor = null;
  if (!card || !window.matchMedia || !window.matchMedia("(hover: hover)").matches) return;
  function load(then) {
    if (byPath) return then();
    if (loading) return;
    loading = true;
    fetch(root + "search.json").then(function (r) { return r.json(); }).then(function (data) {
      byPath = {};
      for (var i = 0; i < data.length; i++) byPath[data[i].p] = data[i];
      then();
    }).catch(function () { byPath = {}; });
  }
  function entryFor(a) {
    var href = a.href;
    if (!href || href.indexOf(base) !== 0) return null;
    var p = href.slice(base.length).split("#")[0];
    return byPath[p] || null;
  }
  function escapeHtml(s) {
    return s.replace(/[&<>"]/g, function (c) { return { "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[c]; });
  }
  function show(a) {
    var e = entryFor(a);
    if (!e || !e.b || a.closest(".side, .pager, #results, .toc")) return;
    if (a.href.split("#")[0] === window.location.href.split("#")[0]) return;
    card.innerHTML = (e.m ? '<img src="' + root + escapeHtml(e.m) + '" alt="">' : "") +
      '<span class="kind">' + escapeHtml(e.k) + '</span><span class="name">' + escapeHtml(e.d) +
      '</span><span class="brief">' + escapeHtml(e.b) + "</span>";
    card.hidden = false;
    var r = a.getBoundingClientRect(), w = card.offsetWidth, h = card.offsetHeight;
    var x = Math.min(Math.max(8, r.left), window.innerWidth - w - 8);
    var y = r.bottom + 6 + h > window.innerHeight ? r.top - h - 6 : r.bottom + 6;
    card.style.left = x + window.scrollX + "px";
    card.style.top = y + window.scrollY + "px";
    shownFor = a;
  }
  function hide() { clearTimeout(timer); card.hidden = true; shownFor = null; }
  document.addEventListener("mouseover", function (ev) {
    var a = ev.target.closest && ev.target.closest("main a[href]");
    if (!a || a === shownFor) return;
    hide();
    timer = setTimeout(function () { load(function () { show(a); }); }, 250);
  });
  document.addEventListener("mouseout", function (ev) {
    var a = ev.target.closest && ev.target.closest("main a[href]");
    if (a && (!ev.relatedTarget || !a.contains(ev.relatedTarget))) hide();
  });
  window.addEventListener("scroll", hide, { passive: true });
})();
