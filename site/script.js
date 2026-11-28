(() => {
  const root = document.documentElement;
  const header = document.querySelector(".site-header");
  const themeButton = document.querySelector("#theme-toggle");
  const themeMeta = document.querySelector('meta[name="theme-color"]');
  const menuButton = document.querySelector("#menu-toggle");
  const nav = document.querySelector("#primary-nav");

  const themeName = () => (root.dataset.theme === "light" ? "light" : "dark");

  function syncTheme() {
    const light = themeName() === "light";
    if (themeButton) {
      themeButton.setAttribute("aria-label", light ? "Switch to dark theme" : "Switch to light theme");
      themeButton.setAttribute("title", light ? "Switch to dark theme" : "Switch to light theme");
    }
    if (themeMeta) themeMeta.setAttribute("content", light ? "#f4f5f9" : "#0a0c12");
  }

  syncTheme();

  if (themeButton) {
    themeButton.addEventListener("click", () => {
      root.dataset.theme = themeName() === "light" ? "dark" : "light";
      try {
        localStorage.setItem("ma-site-theme", root.dataset.theme);
      } catch (_) {}
      syncTheme();
    });
  }

  function setMenu(open) {
    if (!header || !menuButton) return;
    header.dataset.menuOpen = String(open);
    menuButton.setAttribute("aria-expanded", String(open));
    menuButton.setAttribute("aria-label", open ? "Close menu" : "Open menu");
  }

  if (menuButton) {
    menuButton.addEventListener("click", () => {
      setMenu(header.dataset.menuOpen !== "true");
    });
  }

  if (nav) {
    nav.addEventListener("click", (event) => {
      if (event.target.closest("a")) setMenu(false);
    });
  }

  document.addEventListener("click", (event) => {
    if (!header || header.dataset.menuOpen !== "true") return;
    if (!header.contains(event.target)) setMenu(false);
  });

  document.addEventListener("keydown", (event) => {
    if (event.key === "Escape") setMenu(false);
  });

  window.addEventListener("resize", () => {
    if (window.innerWidth > 840) setMenu(false);
  });

  async function copyText(text) {
    if (navigator.clipboard && window.isSecureContext) {
      await navigator.clipboard.writeText(text);
      return;
    }
    const area = document.createElement("textarea");
    area.value = text;
    area.setAttribute("readonly", "");
    area.style.position = "fixed";
    area.style.opacity = "0";
    document.body.appendChild(area);
    area.select();
    document.execCommand("copy");
    area.remove();
  }

  document.querySelectorAll("[data-copy-target]").forEach((button) => {
    const original = button.textContent;
    button.addEventListener("click", async () => {
      const target = document.getElementById(button.dataset.copyTarget);
      if (!target) return;
      try {
        await copyText(target.textContent.trim());
        button.textContent = "Copied";
        button.classList.add("is-copied");
        window.setTimeout(() => {
          button.textContent = original;
          button.classList.remove("is-copied");
        }, 1600);
      } catch (_) {
        button.textContent = "Select";
        target.focus?.();
      }
    });
  });
})();
