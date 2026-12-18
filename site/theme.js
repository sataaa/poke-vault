// The theme switch: the Poké Ball (light) and Ultra Ball (dark) buttons in the top band. Without a
// choice the page follows the system's setting; a choice is kept in this browser. Loaded in the
// head, before the page is drawn, so a chosen theme never flashes the other one first.
(() => {
  const KEY = "pv-theme";
  const root = document.documentElement;
  const system = matchMedia("(prefers-color-scheme: dark)");
  let saved = null;
  try { saved = localStorage.getItem(KEY); } catch (e) { /* storage off: follow the system */ }
  const current = () => (saved === "light" || saved === "dark" ? saved : system.matches ? "dark" : "light");

  const apply = () => {
    const theme = current();
    root.dataset.theme = theme;
    // The dark pictures are <source media="(prefers-color-scheme: dark)">: they now follow the switch.
    for (const s of document.querySelectorAll("picture source[data-dark], picture source[media*='prefers-color-scheme: dark']")) {
      s.dataset.dark = "";
      s.media = theme === "dark" ? "all" : "not all";
    }
    for (const b of document.querySelectorAll(".theme button")) b.setAttribute("aria-pressed", String(b.value === theme));
  };

  apply();
  system.addEventListener("change", apply);
  document.addEventListener("DOMContentLoaded", () => {
    apply();
    for (const b of document.querySelectorAll(".theme button")) {
      b.addEventListener("click", () => {
        saved = b.value;
        try { localStorage.setItem(KEY, saved); } catch (e) { /* the choice lasts this visit only */ }
        apply();
      });
    }
  });
})();
