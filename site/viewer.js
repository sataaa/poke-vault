// The picture viewer: a picture of the page opens large over it, with arrows to the next and the
// previous one. Without this script each picture is still a link to its full-size file.
(() => {
  const all = Array.from(document.querySelectorAll("a.zoom"));
  // One stop per picture: the hero shows the same picture as its card.
  const links = all.filter((a, i) => all.findIndex((b) => b.href === a.href) === i);
  if (!links.length || typeof HTMLDialogElement !== "function") return;

  const dlg = document.createElement("dialog");
  dlg.className = "viewer";
  dlg.setAttribute("aria-label", "Picture viewer");
  dlg.innerHTML =
    '<figure><img alt=""><figcaption><span class="cap"></span><span class="count"></span></figcaption></figure>' +
    '<button type="button" class="nav prev" aria-label="Previous picture">‹</button>' +
    '<button type="button" class="nav next" aria-label="Next picture">›</button>' +
    '<button type="button" class="close" aria-label="Close">×</button>';
  document.body.append(dlg);
  const img = dlg.querySelector("img");
  const cap = dlg.querySelector(".cap");
  const count = dlg.querySelector(".count");
  let at = 0;
  let opener = null; // the link that opened the viewer gets the focus back
  let swiped = false; // the click that ends a swipe does not close the viewer

  // The picture in the theme the page shows (its dark source when that applies), else the link's file.
  // A picture not loaded yet (lazy) has no currentSrc, so the source is asked instead.
  const src = (i) => {
    const dark = links[i].querySelector("source");
    return dark && matchMedia(dark.media).matches ? new URL(dark.srcset, document.baseURI).href : links[i].href;
  };
  const show = (i) => {
    at = (i + links.length) % links.length;
    const shown = links[at].querySelector("img");
    img.src = src(at);
    img.alt = shown ? shown.alt : "";
    cap.textContent = links[at].dataset.caption || "";
    count.textContent = `${at + 1} / ${links.length}`;
    // The neighbours load meanwhile, so the arrows turn at once.
    for (const j of [at + 1, at - 1]) new Image().src = src((j + links.length) % links.length);
  };

  all.forEach((a) =>
    a.addEventListener("click", (e) => {
      if (e.button !== 0 || e.ctrlKey || e.metaKey || e.shiftKey || e.altKey) return; // a new tab stays possible
      e.preventDefault();
      opener = a;
      show(links.findIndex((b) => b.href === a.href));
      dlg.showModal();
      dlg.querySelector(".next").focus();
    })
  );
  dlg.querySelector(".prev").addEventListener("click", () => show(at - 1));
  dlg.querySelector(".next").addEventListener("click", () => show(at + 1));
  dlg.querySelector(".close").addEventListener("click", () => dlg.close());
  dlg.addEventListener("close", () => (opener || links[at]).focus({ preventScroll: true }));
  // A click beside the picture closes it.
  dlg.addEventListener("click", (e) => {
    if (swiped) swiped = false;
    else if (e.target === dlg || e.target.tagName === "FIGURE") dlg.close();
  });
  dlg.addEventListener("keydown", (e) => {
    if (e.key === "ArrowRight") show(at + 1);
    else if (e.key === "ArrowLeft") show(at - 1);
    else if (e.key === "Home") show(0);
    else if (e.key === "End") show(links.length - 1);
    else return;
    e.preventDefault();
  });
  // A swipe to the side on a touch screen.
  let x0 = null;
  dlg.addEventListener("pointerdown", (e) => {
    swiped = false;
    x0 = e.pointerType !== "mouse" ? e.clientX : null;
  });
  dlg.addEventListener("pointerup", (e) => {
    if (x0 === null) return;
    const dx = e.clientX - x0;
    x0 = null;
    swiped = Math.abs(dx) > 50;
    if (swiped) show(dx < 0 ? at + 1 : at - 1);
  });
})();
