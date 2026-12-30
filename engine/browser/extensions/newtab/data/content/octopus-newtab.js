/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

/* Native GARGO about:newtab enhancement:
 * - True 144Hz rAF damped spring-physics Squishy Octopus + Angry Foxopus easter egg.
 * - Real crisp origin favicons (never upscaled past 32px; kills grey letter boxes).
 * - Decoupled `Shortcuts on right` & `Feed` toggles inside GARGO's Customize Drawer.
 * - Blank-by-default modular RSS/Atom/JSON/Omarchy feed + 2-tab Plugin Directory.
 */

(() => {
  "use strict";

  if (globalThis.__OCTOPUS_NEWTAB_INIT__) {
    return;
  }
  globalThis.__OCTOPUS_NEWTAB_INIT__ = true;

  const FOXOPUS_URL = "chrome://newtab/content/data/content/assets/foxopus.png";
  const FEED_SCHEMA_TEXT = JSON.stringify(
    {
      version: 1,
      id: "hacker-news",
      title: "Hacker News",
      enabled: true,
      type: "rss",
      url: "https://hnrss.org/frontpage",
      refresh_minutes: 15,
      items_path: "items",
      map: {
        title: "title",
        url: "url",
        summary: "summary",
        date: "date",
        tag: "tag",
      },
    },
    null,
    2
  );

  // 14-language compact UI dictionary keyed by navigator.language.
  const I18N = {
    en: {
      dockRight: "Shortcuts on right",
      feed: "Feed",
      addSource: "+ Add Source",
      refresh: "Refresh",
      close: "Close",
      directoryTitle: "Feed Sources",
      tabPlugins: "Plugins",
      tabAgents: "JSON / Agents",
      install: "Install",
      installed: "Installed",
      applyJson: "Save JSON",
      copySchema: "Copy Schema",
      copied: "Copied",
      diskHint: "Drop-in folder: ~/.config/octopus/feed.d/*.json",
      customUrl: "Custom RSS / Atom URL",
      add: "Add",
      jsonAgentsLink: "JSON / Agents",
    },
    de: {
      dockRight: "Verknüpfungen rechts",
      feed: "Feed",
      addSource: "+ Quelle hinzufügen",
      refresh: "Aktualisieren",
      close: "Schließen",
      directoryTitle: "Feed-Quellen",
      tabPlugins: "Plugins",
      tabAgents: "JSON / Agenten",
      install: "Installieren",
      installed: "Installiert",
      applyJson: "JSON speichern",
      copySchema: "Schema kopieren",
      copied: "Kopiert",
      diskHint: "Drop-in-Ordner: ~/.config/octopus/feed.d/*.json",
      customUrl: "Eigene RSS-/Atom-URL",
      add: "Hinzufügen",
      jsonAgentsLink: "JSON / Agenten",
    },
    fr: {
      dockRight: "Raccourcis à droite",
      feed: "Flux",
      addSource: "+ Ajouter une source",
      refresh: "Actualiser",
      close: "Fermer",
      directoryTitle: "Sources de flux",
      tabPlugins: "Extensions",
      tabAgents: "JSON / Agents",
      install: "Installer",
      installed: "Installé",
      applyJson: "Enregistrer JSON",
      copySchema: "Copier le schéma",
      copied: "Copié",
      diskHint: "Dossier : ~/.config/octopus/feed.d/*.json",
      customUrl: "URL RSS / Atom personnalisée",
      add: "Ajouter",
      jsonAgentsLink: "JSON / Agents",
    },
    es: {
      dockRight: "Atajos a la derecha",
      feed: "Feed",
      addSource: "+ Añadir fuente",
      refresh: "Actualizar",
      close: "Cerrar",
      directoryTitle: "Fuentes de feed",
      tabPlugins: "Complementos",
      tabAgents: "JSON / Agentes",
      install: "Instalar",
      installed: "Instalado",
      applyJson: "Guardar JSON",
      copySchema: "Copiar esquema",
      copied: "Copiado",
      diskHint: "Carpeta: ~/.config/octopus/feed.d/*.json",
      customUrl: "URL RSS / Atom personalizada",
      add: "Añadir",
      jsonAgentsLink: "JSON / Agentes",
    },
    pt: {
      dockRight: "Atalhos à direita",
      feed: "Feed",
      addSource: "+ Adicionar fonte",
      refresh: "Atualizar",
      close: "Fechar",
      directoryTitle: "Fontes de feed",
      tabPlugins: "Plugins",
      tabAgents: "JSON / Agentes",
      install: "Instalar",
      installed: "Instalado",
      applyJson: "Salvar JSON",
      copySchema: "Copiar esquema",
      copied: "Copiado",
      diskHint: "Pasta: ~/.config/octopus/feed.d/*.json",
      customUrl: "URL RSS / Atom personalizada",
      add: "Adicionar",
      jsonAgentsLink: "JSON / Agentes",
    },
    it: {
      dockRight: "Scorciatoie a destra",
      feed: "Feed",
      addSource: "+ Aggiungi fonte",
      refresh: "Aggiorna",
      close: "Chiudi",
      directoryTitle: "Fonti feed",
      tabPlugins: "Plugin",
      tabAgents: "JSON / Agenti",
      install: "Installa",
      installed: "Installato",
      applyJson: "Salva JSON",
      copySchema: "Copia schema",
      copied: "Copiato",
      diskHint: "Cartella: ~/.config/octopus/feed.d/*.json",
      customUrl: "URL RSS / Atom personalizzato",
      add: "Aggiungi",
      jsonAgentsLink: "JSON / Agenti",
    },
    nl: {
      dockRight: "Snelkoppelingen rechts",
      feed: "Feed",
      addSource: "+ Bron toevoegen",
      refresh: "Vernieuwen",
      close: "Sluiten",
      directoryTitle: "Feedbronnen",
      tabPlugins: "Plug-ins",
      tabAgents: "JSON / Agents",
      install: "Installeren",
      installed: "Geïnstalleerd",
      applyJson: "JSON opslaan",
      copySchema: "Schema kopiëren",
      copied: "Gekopieerd",
      diskHint: "Map: ~/.config/octopus/feed.d/*.json",
      customUrl: "Aangepaste RSS-/Atom-URL",
      add: "Toevoegen",
      jsonAgentsLink: "JSON / Agents",
    },
    pl: {
      dockRight: "Skróty po prawej",
      feed: "Kanał",
      addSource: "+ Dodaj źródło",
      refresh: "Odśwież",
      close: "Zamknij",
      directoryTitle: "Źródła kanałów",
      tabPlugins: "Wtyczki",
      tabAgents: "JSON / Agenci",
      install: "Zainstaluj",
      installed: "Zainstalowano",
      applyJson: "Zapisz JSON",
      copySchema: "Kopiuj schemat",
      copied: "Skopiowano",
      diskHint: "Folder: ~/.config/octopus/feed.d/*.json",
      customUrl: "Własny adres RSS / Atom",
      add: "Dodaj",
      jsonAgentsLink: "JSON / Agenci",
    },
    ru: {
      dockRight: "Ярлыки справа",
      feed: "Лента",
      addSource: "+ Добавить источник",
      refresh: "Обновить",
      close: "Закрыть",
      directoryTitle: "Источники ленты",
      tabPlugins: "Плагины",
      tabAgents: "JSON / Агенты",
      install: "Установить",
      installed: "Установлено",
      applyJson: "Сохранить JSON",
      copySchema: "Копировать схему",
      copied: "Скопировано",
      diskHint: "Папка: ~/.config/octopus/feed.d/*.json",
      customUrl: "Свой RSS / Atom URL",
      add: "Добавить",
      jsonAgentsLink: "JSON / Агенты",
    },
    uk: {
      dockRight: "Ярлики праворуч",
      feed: "Стрічка",
      addSource: "+ Додати джерело",
      refresh: "Оновити",
      close: "Закрити",
      directoryTitle: "Джерела стрічки",
      tabPlugins: "Плагіни",
      tabAgents: "JSON / Агенти",
      install: "Встановити",
      installed: "Встановлено",
      applyJson: "Зберегти JSON",
      copySchema: "Копіювати схему",
      copied: "Скопійовано",
      diskHint: "Тека: ~/.config/octopus/feed.d/*.json",
      customUrl: "Власний RSS / Atom URL",
      add: "Додати",
      jsonAgentsLink: "JSON / Агенти",
    },
    tr: {
      dockRight: "Kısayollar sağda",
      feed: "Akış",
      addSource: "+ Kaynak ekle",
      refresh: "Yenile",
      close: "Kapat",
      directoryTitle: "Akış Kaynakları",
      tabPlugins: "Eklentiler",
      tabAgents: "JSON / Ajanlar",
      install: "Yükle",
      installed: "Yüklü",
      applyJson: "JSON Kaydet",
      copySchema: "Şemayı Kopyala",
      copied: "Kopyalandı",
      diskHint: "Klasör: ~/.config/octopus/feed.d/*.json",
      customUrl: "Özel RSS / Atom URL",
      add: "Ekle",
      jsonAgentsLink: "JSON / Ajanlar",
    },
    ja: {
      dockRight: "ショートカットを右に配置",
      feed: "フィード",
      addSource: "+ ソースを追加",
      refresh: "更新",
      close: "閉じる",
      directoryTitle: "フィードソース",
      tabPlugins: "プラグイン",
      tabAgents: "JSON / エージェント",
      install: "追加",
      installed: "追加済み",
      applyJson: "JSONを保存",
      copySchema: "スキーマをコピー",
      copied: "コピー完了",
      diskHint: "フォルダ: ~/.config/octopus/feed.d/*.json",
      customUrl: "カスタム RSS / Atom URL",
      add: "追加",
      jsonAgentsLink: "JSON / エージェント",
    },
    ko: {
      dockRight: "바로가기 오른쪽 정렬",
      feed: "피드",
      addSource: "+ 소스 추가",
      refresh: "새로고침",
      close: "닫기",
      directoryTitle: "피드 소스",
      tabPlugins: "플러그인",
      tabAgents: "JSON / 에이전트",
      install: "설치",
      installed: "설치됨",
      applyJson: "JSON 저장",
      copySchema: "스키마 복사",
      copied: "복사됨",
      diskHint: "폴더: ~/.config/octopus/feed.d/*.json",
      customUrl: "사용자 지정 RSS / Atom URL",
      add: "추가",
      jsonAgentsLink: "JSON / 에이전트",
    },
    zh: {
      dockRight: "快捷方式靠右",
      feed: "信息流",
      addSource: "+ 添加源",
      refresh: "刷新",
      close: "关闭",
      directoryTitle: "信息流源",
      tabPlugins: "插件",
      tabAgents: "JSON / 智能体",
      install: "安装",
      installed: "已安装",
      applyJson: "保存 JSON",
      copySchema: "复制架构",
      copied: "已复制",
      diskHint: "目录：~/.config/octopus/feed.d/*.json",
      customUrl: "自定义 RSS / Atom URL",
      add: "添加",
      jsonAgentsLink: "JSON / 智能体",
    },
  };

  function getStrings() {
    const raw = (navigator.language || "en").toLowerCase();
    const base = raw.split("-")[0];
    return I18N[base] || I18N.en;
  }

  const STR = getStrings();

  // Privileged AboutNewTabChild/Parent query bridge (falls back to localStorage in standalone tests).
  let nextReqId = 1;
  const pendingQueries = new Map();

  window.addEventListener("OctopusNewTab:Reply", ev => {
    const d = ev.detail || {};
    const resolve = pendingQueries.get(d.id);
    if (resolve) {
      pendingQueries.delete(d.id);
      resolve(d.result);
    }
  });

  function queryParent(name, data) {
    return new Promise(resolve => {
      const id = nextReqId++;
      const timer = setTimeout(() => {
        if (pendingQueries.has(id)) {
          pendingQueries.delete(id);
          resolve(null);
        }
      }, 1500);
      pendingQueries.set(id, res => {
        clearTimeout(timer);
        resolve(res);
      });
      window.dispatchEvent(
        new CustomEvent("OctopusNewTab:Query", {
          detail: { id, name, data: data || {} },
        })
      );
    });
  }

  const state = {
    dockShortcutsRight: false,
    feedEnabled: false,
    sources: [],
    diskSources: [],
    diskErrors: [],
    items: [],
    loadingFeed: false,
  };

  function safeHttpUrl(raw) {
    try {
      const u = new URL(raw);
      return u.protocol === "https:" || u.protocol === "http:" ? u.href : null;
    } catch {
      return null;
    }
  }

  function parseJsonSources(raw) {
    try {
      const arr = JSON.parse(raw || "[]");
      return Array.isArray(arr) ? arr.filter(x => x && typeof x === "object" && x.id) : [];
    } catch {
      return [];
    }
  }

  async function loadPrefs() {
    const res = await queryParent("Octopus:GetPrefs");
    if (res && typeof res === "object" && !res.error) {
      state.dockShortcutsRight = Boolean(res.dockShortcutsRight);
      state.feedEnabled = Boolean(res.feedEnabled);
      state.sources = parseJsonSources(res.feedSources);
    } else {
      try {
        state.dockShortcutsRight = localStorage.getItem("octopus.dockShortcutsRight") === "1";
        state.feedEnabled = localStorage.getItem("octopus.feedEnabled") === "1";
        state.sources = parseJsonSources(localStorage.getItem("octopus.feedSources"));
      } catch {
        // ignore storage errors
      }
    }
    applyLayoutClasses();
  }

  function persistPref(key, value) {
    try {
      if (key === "feedSources") {
        localStorage.setItem("octopus.feedSources", value);
      } else {
        localStorage.setItem(`octopus.${key}`, value ? "1" : "0");
      }
    } catch {
      // ignore
    }
    queryParent("Octopus:SetPref", { key, value });
  }

  function applyLayoutClasses() {
    document.body.classList.toggle("octopus-dock-right", state.dockShortcutsRight);
    document.body.classList.toggle("octopus-feed-enabled", state.feedEnabled);
  }

  // --- True 144Hz rAF damped spring-physics Squishy Octopus + Angry Foxopus ---
  const spring = {
    sy: 1.0,
    vsy: 0.0,
    tilt: 0.0,
    vtilt: 0.0,
    skew: 0.0,
    vskew: 0.0,
    pressed: false,
    targetSy: 1.0,
    targetTilt: 0.0,
    targetSkew: 0.0,
    rafId: 0,
    lastTs: 0,
    pokes: [],
    angryUntil: 0,
    cooldownUntil: 0,
    foxPreloaded: false,
  };

  function prefersReducedMotion() {
    return window.matchMedia?.("(prefers-reduced-motion: reduce)")?.matches === true;
  }

  function preloadFoxopus() {
    if (spring.foxPreloaded) {
      return;
    }
    spring.foxPreloaded = true;
    const img = new Image();
    img.src = FOXOPUS_URL;
  }

  function stepSpring(el, ts) {
    if (!spring.lastTs) {
      spring.lastTs = ts;
    }
    const dt = Math.min(0.033, Math.max(0.001, (ts - spring.lastTs) / 1000));
    spring.lastTs = ts;

    const now = performance.now();
    const stiffness = spring.pressed ? 520 : 420;
    const damping = spring.pressed ? 24 : 13;

    const ay = stiffness * (spring.targetSy - spring.sy) - damping * spring.vsy;
    spring.vsy += ay * dt;
    spring.sy = Math.max(0.42, Math.min(1.42, spring.sy + spring.vsy * dt));

    const at = 360 * (spring.targetTilt - spring.tilt) - 18 * spring.vtilt;
    spring.vtilt += at * dt;
    spring.tilt += spring.vtilt * dt;

    const ak = 360 * (spring.targetSkew - spring.skew) - 18 * spring.vskew;
    spring.vskew += ak * dt;
    spring.skew += spring.vskew * dt;

    const sx = 1 / Math.sqrt(spring.sy);
    const ty = (1 - spring.sy) * 28;
    let shakeX = 0;
    let shakeRot = 0;
    if (now < spring.angryUntil) {
      const remain = (spring.angryUntil - now) / 1400;
      const amp = Math.min(1, remain * 2.2) * 5.5;
      shakeX = Math.sin(now * 0.085) * amp;
      shakeRot = Math.cos(now * 0.095) * amp * 0.7;
    } else if (el.classList.contains("octopus-angry")) {
      el.classList.remove("octopus-angry");
      spring.vsy += 3.8;
    }

    el.style.transform =
      `translate3d(${shakeX.toFixed(2)}px, ${ty.toFixed(2)}px, 0) ` +
      `scale(${sx.toFixed(4)}, ${spring.sy.toFixed(4)}) ` +
      `rotate(${(spring.tilt + shakeRot).toFixed(2)}deg) ` +
      `skewX(${spring.skew.toFixed(2)}deg)`;

    const settled =
      !spring.pressed &&
      now >= spring.angryUntil &&
      Math.abs(spring.sy - 1) < 0.002 &&
      Math.abs(spring.vsy) < 0.01 &&
      Math.abs(spring.tilt) < 0.05 &&
      Math.abs(spring.skew) < 0.05;

    if (settled) {
      spring.sy = 1;
      spring.vsy = 0;
      spring.tilt = 0;
      spring.skew = 0;
      el.style.transform = "";
      spring.rafId = 0;
      spring.lastTs = 0;
      return;
    }
    spring.rafId = requestAnimationFrame(nextTs => stepSpring(el, nextTs));
  }

  function kickSpring(el) {
    if (prefersReducedMotion()) {
      return;
    }
    if (!spring.rafId) {
      spring.lastTs = 0;
      spring.rafId = requestAnimationFrame(ts => stepSpring(el, ts));
    }
  }

  function registerPoke(el) {
    const now = performance.now();
    spring.pokes = spring.pokes.filter(t => now - t < 6000);
    spring.pokes.push(now);
    const count = spring.pokes.length;
    if (now >= spring.cooldownUntil) {
      if (count >= 7 || (count >= 4 && Math.random() < 0.16)) {
        spring.angryUntil = now + 1400;
        spring.cooldownUntil = now + 4000;
        spring.pokes = [];
        el.classList.add("octopus-angry");
        spring.vsy -= 4.2;
      }
    }
  }

  function hookMascot() {
    const logo = document.querySelector(".logo-and-wordmark .logo");
    if (!logo || logo.classList.contains("octopus-mascot-ready")) {
      return;
    }
    logo.classList.add("octopus-mascot-ready");
    logo.setAttribute("role", "button");
    logo.setAttribute("tabindex", "0");
    logo.setAttribute("aria-label", "Octopus");
    preloadFoxopus();

    const updateKnead = ev => {
      const rect = logo.getBoundingClientRect();
      const nx = Math.max(-1, Math.min(1, ((ev.clientX - rect.left) / rect.width) * 2 - 1));
      spring.targetTilt = nx * 8.5;
      spring.targetSkew = nx * -7.0;
    };

    logo.addEventListener("pointerdown", ev => {
      if (ev.button !== 0) {
        return;
      }
      logo.setPointerCapture?.(ev.pointerId);
      spring.pressed = true;
      spring.targetSy = 0.58;
      spring.vsy -= 3.2;
      updateKnead(ev);
      registerPoke(logo);
      kickSpring(logo);
    });

    logo.addEventListener("pointermove", ev => {
      if (!spring.pressed) {
        return;
      }
      updateKnead(ev);
      kickSpring(logo);
    });

    const release = () => {
      if (!spring.pressed) {
        return;
      }
      spring.pressed = false;
      spring.targetSy = 1.0;
      spring.targetTilt = 0.0;
      spring.targetSkew = 0.0;
      spring.vsy += 5.4;
      kickSpring(logo);
    };
    logo.addEventListener("pointerup", release);
    logo.addEventListener("pointercancel", release);

    logo.addEventListener("keydown", ev => {
      if (ev.key === "Enter" || ev.key === " ") {
        ev.preventDefault();
        spring.sy = 0.62;
        spring.vsy = 6.0;
        registerPoke(logo);
        kickSpring(logo);
      }
    });
  }

  // --- Force crisp real favicons (kills grey letter boxes; never upscales) ---
  function enhanceFavicons() {
    const tiles = document.querySelectorAll(".top-site-outer");
    for (const tile of tiles) {
      if (tile.dataset.octopusIconChecked === "1") {
        continue;
      }
      const link = tile.querySelector("a.top-site-button, a");
      const iconWrap = tile.querySelector(".icon-wrapper");
      if (!link || !iconWrap || !link.href) {
        continue;
      }
      const safe = safeHttpUrl(link.href);
      if (!safe) {
        continue;
      }
      const letter = tile.querySelector(".letter-fallback");
      const bgIcon = tile.querySelector(".top-site-icon");
      const hasBg =
        bgIcon &&
        getComputedStyle(bgIcon).backgroundImage &&
        getComputedStyle(bgIcon).backgroundImage !== "none";
      if (!letter && hasBg) {
        tile.dataset.octopusIconChecked = "1";
        continue;
      }
      tile.dataset.octopusIconChecked = "1";
      const origin = new URL(safe).origin;
      const img = document.createElement("img");
      img.className = "octopus-forced-icon";
      img.alt = "";
      img.decoding = "async";
      let triedOriginIco = false;
      img.addEventListener("load", () => {
        if (img.naturalWidth > 0) {
          tile.classList.add("octopus-has-forced-icon");
        }
      });
      img.addEventListener("error", () => {
        if (!triedOriginIco) {
          triedOriginIco = true;
          img.src = `${origin}/favicon.ico`;
        } else {
          img.remove();
        }
      });
      img.src = `page-icon:${origin}/`;
      iconWrap.appendChild(img);
    }
  }

  // --- Customize Drawer decoupled toggles (`Shortcuts on right` + `Feed`) ---
  function makeToggleRow(id, label, initial, onChange) {
    const row = document.createElement("div");
    row.className = "more-information octopus-custom-row";
    const toggle = document.createElement("moz-toggle");
    toggle.id = id;
    toggle.setAttribute("label", label);
    if (initial) {
      toggle.setAttribute("pressed", "");
    }
    toggle.pressed = initial;
    toggle.addEventListener("toggle", () => {
      onChange(Boolean(toggle.pressed));
    });
    row.appendChild(toggle);
    return { row, toggle };
  }

  function enhanceCustomizeDrawer() {
    const shortcutsWrapper = document.querySelector(
      "#shortcuts-section .more-info-top-wrapper"
    );
    if (shortcutsWrapper && !document.getElementById("octopus-dock-right-toggle")) {
      const { row } = makeToggleRow(
        "octopus-dock-right-toggle",
        STR.dockRight,
        state.dockShortcutsRight,
        val => {
          state.dockShortcutsRight = val;
          persistPref("dockShortcutsRight", val);
          applyLayoutClasses();
        }
      );
      shortcutsWrapper.appendChild(row);
    }

    const shortcutsSection = document.getElementById("shortcuts-section");
    if (shortcutsSection && !document.getElementById("octopus-feed-section")) {
      const divider = document.createElement("span");
      divider.className = "divider";
      divider.setAttribute("role", "separator");

      const section = document.createElement("div");
      section.id = "octopus-feed-section";
      section.className = "section";

      const { row } = makeToggleRow(
        "octopus-feed-toggle",
        STR.feed,
        state.feedEnabled,
        val => {
          state.feedEnabled = val;
          persistPref("feedEnabled", val);
          applyLayoutClasses();
          if (val) {
            refreshFeed();
          }
        }
      );
      section.appendChild(row);

      const agentLink = document.createElement("button");
      agentLink.type = "button";
      agentLink.className = "octopus-drawer-agent-link";
      agentLink.textContent = STR.jsonAgentsLink;
      agentLink.addEventListener("click", () => openDirectoryModal("agents"));
      section.appendChild(agentLink);

      shortcutsSection.after(divider, section);
    }
  }

  // --- Modular Feed Directory & Safe Parser ---
  const CURATED_PLUGINS = [
    {
      id: "hacker-news",
      title: "Hacker News",
      desc: "Frontpage RSS",
      type: "rss",
      url: "https://hnrss.org/frontpage",
    },
    {
      id: "lobsters",
      title: "Lobsters",
      desc: "Computing links RSS",
      type: "rss",
      url: "https://lobste.rs/rss",
    },
    {
      id: "lwn",
      title: "LWN.net",
      desc: "Linux & kernel headlines",
      type: "rss",
      url: "https://lwn.net/headlines/rss",
    },
    {
      id: "phoronix",
      title: "Phoronix",
      desc: "Linux hardware & GPU news",
      type: "rss",
      url: "https://www.phoronix.com/rss.php",
    },
  ];

  function allActiveSources() {
    const map = new Map();
    for (const s of state.diskSources) {
      if (s && s.id && s.enabled !== false) {
        map.set(s.id, s);
      }
    }
    for (const s of state.sources) {
      if (s && s.id && s.enabled !== false) {
        map.set(s.id, s);
      }
    }
    return [...map.values()];
  }

  function isInstalled(id) {
    return state.sources.some(s => s.id === id && s.enabled !== false);
  }

  function toggleSource(plugin) {
    const idx = state.sources.findIndex(s => s.id === plugin.id);
    if (idx >= 0) {
      state.sources.splice(idx, 1);
    } else {
      state.sources.push({
        version: 1,
        id: plugin.id,
        title: plugin.title,
        enabled: true,
        type: plugin.type || "rss",
        url: plugin.url,
      });
    }
    persistPref("feedSources", JSON.stringify(state.sources));
    renderFeed();
    if (state.feedEnabled) {
      refreshFeed();
    }
  }

  function getByDotPath(obj, path) {
    if (!path) {
      return obj;
    }
    let cur = obj;
    for (const seg of String(path).split(".")) {
      if (cur == null || typeof cur !== "object") {
        return undefined;
      }
      cur = cur[seg];
    }
    return cur;
  }

  function parseRssOrAtom(text, sourceTitle, kind) {
    const doc = new DOMParser().parseFromString(text, "application/xml");
    if (doc.querySelector("parsererror")) {
      return [];
    }
    const items = [];
    if (kind === "atom" || doc.querySelector("feed > entry")) {
      for (const el of doc.querySelectorAll("entry")) {
        const title = el.querySelector("title")?.textContent?.trim() || "";
        const linkEl = el.querySelector("link[href]");
        const url = safeHttpUrl(linkEl?.getAttribute("href") || "");
        const date = el.querySelector("updated, published")?.textContent?.trim() || "";
        if (title && url) {
          items.push({ title, url, source: sourceTitle, date });
        }
      }
    } else {
      for (const el of doc.querySelectorAll("item")) {
        const title = el.querySelector("title")?.textContent?.trim() || "";
        const url = safeHttpUrl(el.querySelector("link")?.textContent?.trim() || "");
        const date = el.querySelector("pubDate, date")?.textContent?.trim() || "";
        if (title && url) {
          items.push({ title, url, source: sourceTitle, date });
        }
      }
    }
    return items.slice(0, 18);
  }

  function parseJsonFeed(data, src) {
    const arr = src.items_path ? getByDotPath(data, src.items_path) : (Array.isArray(data) ? data : data?.items);
    if (!Array.isArray(arr)) {
      return [];
    }
    const m = src.map || {};
    const out = [];
    for (const row of arr) {
      if (!row || typeof row !== "object") {
        continue;
      }
      const title = String(row[m.title || "title"] || "").trim();
      const url = safeHttpUrl(String(row[m.url || "url"] || ""));
      const date = String(row[m.date || "date"] || row.timestamp || "").trim();
      if (title && url) {
        out.push({ title, url, source: src.title || src.id, date });
      }
    }
    return out.slice(0, 18);
  }

  async function refreshFeed() {
    if (!state.feedEnabled || state.loadingFeed) {
      return;
    }
    state.loadingFeed = true;
    const disk = await queryParent("OctopusFeed:ListDisk");
    if (disk && Array.isArray(disk.plugins)) {
      state.diskSources = disk.plugins;
      state.diskErrors = Array.isArray(disk.errors) ? disk.errors : [];
    }
    const active = allActiveSources();
    const collected = [];
    for (const src of active) {
      if (src.type === "items" && Array.isArray(src.items)) {
        for (const it of src.items) {
          const url = safeHttpUrl(it?.url || "");
          if (it?.title && url) {
            collected.push({
              title: String(it.title),
              url,
              source: String(it.source || src.title || src.id),
              date: String(it.timestamp || ""),
            });
          }
        }
        continue;
      }
      const safe = safeHttpUrl(src.url || "");
      if (!safe) {
        continue;
      }
      try {
        const resp = await fetch(safe, { credentials: "omit" });
        if (!resp.ok) {
          continue;
        }
        const text = await resp.text();
        if (src.type === "json") {
          collected.push(...parseJsonFeed(JSON.parse(text), src));
        } else {
          collected.push(...parseRssOrAtom(text, src.title || src.id, src.type));
        }
      } catch {
        // isolate failing feed sources
      }
    }
    state.items = collected.slice(0, 60);
    state.loadingFeed = false;
    renderFeed();
  }

  function ensureFeedContainer() {
    let root = document.getElementById("octopus-feed-root");
    if (root) {
      return root;
    }
    root = document.createElement("section");
    root.id = "octopus-feed-root";
    const anchor =
      document.querySelector("main") || document.getElementById("root") || document.body;
    anchor.appendChild(root);
    return root;
  }

  function renderFeed() {
    const root = ensureFeedContainer();
    root.replaceChildren();
    const active = allActiveSources();
    if (active.length === 0 && state.items.length === 0) {
      // Ultra-clean blank default state: ONLY a single `+ Add Source` button.
      const empty = document.createElement("div");
      empty.className = "octopus-feed-empty";
      const addBtn = document.createElement("button");
      addBtn.type = "button";
      addBtn.className = "octopus-btn octopus-btn-primary";
      addBtn.textContent = STR.addSource;
      addBtn.addEventListener("click", () => openDirectoryModal("plugins"));
      empty.appendChild(addBtn);
      root.appendChild(empty);
      return;
    }

    const bar = document.createElement("div");
    bar.className = "octopus-feed-toolbar";
    const title = document.createElement("div");
    title.className = "octopus-feed-toolbar-title";
    title.textContent = `${STR.feed} (${active.length})`;
    const actions = document.createElement("div");
    actions.className = "octopus-feed-toolbar-actions";

    const refreshBtn = document.createElement("button");
    refreshBtn.type = "button";
    refreshBtn.className = "octopus-btn";
    refreshBtn.textContent = STR.refresh;
    refreshBtn.addEventListener("click", () => refreshFeed());

    const addBtn = document.createElement("button");
    addBtn.type = "button";
    addBtn.className = "octopus-btn octopus-btn-primary";
    addBtn.textContent = STR.addSource;
    addBtn.addEventListener("click", () => openDirectoryModal("plugins"));

    actions.append(refreshBtn, addBtn);
    bar.append(title, actions);
    root.appendChild(bar);

    const list = document.createElement("div");
    list.className = "octopus-feed-list";
    for (const item of state.items) {
      const card = document.createElement("a");
      card.className = "octopus-feed-card";
      card.href = item.url;
      card.rel = "noopener noreferrer";
      const t = document.createElement("div");
      t.className = "octopus-feed-card-title";
      t.textContent = item.title;
      const meta = document.createElement("div");
      meta.className = "octopus-feed-card-meta";
      const s = document.createElement("span");
      s.textContent = item.source;
      meta.appendChild(s);
      if (item.date) {
        const d = document.createElement("span");
        d.textContent = item.date;
        meta.appendChild(d);
      }
      card.append(t, meta);
      list.appendChild(card);
    }
    root.appendChild(list);
  }

  function openDirectoryModal(initialTab) {
    document.querySelector(".octopus-modal-backdrop")?.remove();
    let activeTab = initialTab === "agents" ? "agents" : "plugins";

    const backdrop = document.createElement("div");
    backdrop.className = "octopus-modal-backdrop";
    backdrop.addEventListener("click", ev => {
      if (ev.target === backdrop) {
        backdrop.remove();
      }
    });

    const modal = document.createElement("div");
    modal.className = "octopus-modal";
    modal.setAttribute("role", "dialog");
    modal.setAttribute("aria-modal", "true");

    const header = document.createElement("div");
    header.className = "octopus-modal-header";
    const hTitle = document.createElement("div");
    hTitle.className = "octopus-modal-title";
    hTitle.textContent = STR.directoryTitle;
    const closeBtn = document.createElement("button");
    closeBtn.type = "button";
    closeBtn.className = "octopus-btn";
    closeBtn.textContent = STR.close;
    closeBtn.addEventListener("click", () => backdrop.remove());
    header.append(hTitle, closeBtn);

    const tabs = document.createElement("div");
    tabs.className = "octopus-modal-tabs";
    const tPlugins = document.createElement("button");
    tPlugins.type = "button";
    tPlugins.className = "octopus-tab-btn";
    tPlugins.textContent = STR.tabPlugins;
    const tAgents = document.createElement("button");
    tAgents.type = "button";
    tAgents.className = "octopus-tab-btn";
    tAgents.textContent = STR.tabAgents;
    tabs.append(tPlugins, tAgents);

    const body = document.createElement("div");
    body.className = "octopus-modal-body";

    const renderBody = () => {
      body.replaceChildren();
      tPlugins.classList.toggle("active", activeTab === "plugins");
      tAgents.classList.toggle("active", activeTab === "agents");

      if (activeTab === "plugins") {
        for (const p of CURATED_PLUGINS) {
          const row = document.createElement("div");
          row.className = "octopus-plugin-row";
          const info = document.createElement("div");
          info.className = "octopus-plugin-info";
          const name = document.createElement("div");
          name.className = "octopus-plugin-name";
          name.textContent = p.title;
          const desc = document.createElement("div");
          desc.className = "octopus-plugin-desc";
          desc.textContent = p.desc;
          info.append(name, desc);

          const btn = document.createElement("button");
          btn.type = "button";
          const inst = isInstalled(p.id);
          btn.className = `octopus-btn ${inst ? "octopus-btn-installed" : "octopus-btn-primary"}`;
          btn.textContent = inst ? STR.installed : STR.install;
          btn.addEventListener("click", () => {
            toggleSource(p);
            renderBody();
          });
          row.append(info, btn);
          body.appendChild(row);
        }

        const quickSpecs = [
          {
            idPrefix: "gh-",
            title: "GitHub Releases",
            placeholder: "owner/repo",
            build: val => `https://github.com/${val.trim()}/releases.atom`,
            type: "atom",
            validate: val => /^[A-Za-z0-9_.-]+\/[A-Za-z0-9_.-]+$/.test(val.trim()),
          },
          {
            idPrefix: "yt-",
            title: "YouTube Channel",
            placeholder: "UC...",
            build: val => `https://www.youtube.com/feeds/videos.xml?channel_id=${encodeURIComponent(val.trim())}`,
            type: "atom",
            validate: val => /^UC[A-Za-z0-9_-]{8,}$/.test(val.trim()),
          },
          {
            idPrefix: "reddit-",
            title: "Subreddit",
            placeholder: "r/firefox",
            build: val => {
              const name = val.trim().replace(/^r\//, "");
              return `https://www.reddit.com/r/${encodeURIComponent(name)}/.rss`;
            },
            type: "atom",
            validate: val => /^(r\/)?[A-Za-z0-9_]{2,32}$/.test(val.trim()),
          },
        ];

        for (const spec of quickSpecs) {
          const row = document.createElement("div");
          row.className = "octopus-plugin-row";
          const info = document.createElement("div");
          info.className = "octopus-plugin-info";
          const name = document.createElement("div");
          name.className = "octopus-plugin-name";
          name.textContent = spec.title;
          const form = document.createElement("div");
          form.className = "octopus-inline-form";
          const input = document.createElement("input");
          input.className = "octopus-input";
          input.placeholder = spec.placeholder;
          const btn = document.createElement("button");
          btn.type = "button";
          btn.className = "octopus-btn octopus-btn-primary";
          btn.textContent = STR.add;
          btn.addEventListener("click", () => {
            if (!spec.validate(input.value)) {
              return;
            }
            const clean = input.value.trim();
            toggleSource({
              id: spec.idPrefix + clean.toLowerCase().replace(/[^a-z0-9]+/g, "-"),
              title: `${spec.title}: ${clean}`,
              type: spec.type,
              url: spec.build(clean),
            });
            input.value = "";
            renderBody();
          });
          form.append(input, btn);
          info.append(name, form);
          row.appendChild(info);
          body.appendChild(row);
        }

        const customRow = document.createElement("div");
        customRow.className = "octopus-plugin-row";
        const customInfo = document.createElement("div");
        customInfo.className = "octopus-plugin-info";
        const cTitle = document.createElement("div");
        cTitle.className = "octopus-plugin-name";
        cTitle.textContent = STR.customUrl;
        const cForm = document.createElement("div");
        cForm.className = "octopus-inline-form";
        const cInput = document.createElement("input");
        cInput.className = "octopus-input";
        cInput.placeholder = "https://example.com/feed.xml";
        const cBtn = document.createElement("button");
        cBtn.type = "button";
        cBtn.className = "octopus-btn octopus-btn-primary";
        cBtn.textContent = STR.add;
        cBtn.addEventListener("click", () => {
          const safe = safeHttpUrl(cInput.value.trim());
          if (!safe) {
            return;
          }
          const host = new URL(safe).hostname;
          toggleSource({
            id: `custom-${host}-${Date.now()}`,
            title: host,
            type: "rss",
            url: safe,
          });
          cInput.value = "";
          renderBody();
        });
        cForm.append(cInput, cBtn);
        customInfo.append(cTitle, cForm);
        customRow.appendChild(customInfo);
        body.appendChild(customRow);
      } else {
        const hint = document.createElement("div");
        hint.className = "octopus-status-msg";
        hint.textContent = STR.diskHint;

        const schemaBox = document.createElement("pre");
        schemaBox.className = "octopus-schema-box";
        schemaBox.textContent = FEED_SCHEMA_TEXT;

        const copyBtn = document.createElement("button");
        copyBtn.type = "button";
        copyBtn.className = "octopus-btn";
        copyBtn.textContent = STR.copySchema;
        copyBtn.addEventListener("click", async () => {
          try {
            await navigator.clipboard.writeText(FEED_SCHEMA_TEXT);
            copyBtn.textContent = STR.copied;
            setTimeout(() => {
              copyBtn.textContent = STR.copySchema;
            }, 1200);
          } catch {
            // clipboard denied
          }
        });

        const editor = document.createElement("textarea");
        editor.className = "octopus-textarea";
        editor.value = JSON.stringify(state.sources, null, 2);

        const status = document.createElement("div");
        status.className = "octopus-status-msg";

        const saveBtn = document.createElement("button");
        saveBtn.type = "button";
        saveBtn.className = "octopus-btn octopus-btn-primary";
        saveBtn.textContent = STR.applyJson;
        saveBtn.addEventListener("click", () => {
          try {
            const parsed = JSON.parse(editor.value);
            if (!Array.isArray(parsed)) {
              status.textContent = "Expected JSON array of feed plugin objects.";
              return;
            }
            state.sources = parsed.filter(x => x && typeof x === "object" && x.id);
            persistPref("feedSources", JSON.stringify(state.sources));
            status.textContent = `Saved ${state.sources.length} source(s).`;
            renderFeed();
            refreshFeed();
          } catch (err) {
            status.textContent = String(err);
          }
        });

        body.append(hint, schemaBox, copyBtn, editor, saveBtn, status);
      }
    };

    tPlugins.addEventListener("click", () => {
      activeTab = "plugins";
      renderBody();
    });
    tAgents.addEventListener("click", () => {
      activeTab = "agents";
      renderBody();
    });

    modal.append(header, tabs, body);
    backdrop.appendChild(modal);
    document.body.appendChild(backdrop);
    renderBody();
  }

  let syncScheduled = false;
  function scheduleEnhance() {
    if (syncScheduled) {
      return;
    }
    syncScheduled = true;
    queueMicrotask(() => {
      syncScheduled = false;
      hookMascot();
      enhanceFavicons();
      enhanceCustomizeDrawer();
      if (!document.getElementById("octopus-feed-root")) {
        renderFeed();
      }
    });
  }

  async function init() {
    await loadPrefs();
    scheduleEnhance();
    if (state.feedEnabled) {
      refreshFeed();
    }
    const mo = new MutationObserver(mutations => {
      for (const m of mutations) {
        const t = m.target;
        if (
          t?.closest?.("#octopus-feed-root") ||
          t?.closest?.(".octopus-modal-backdrop") ||
          t?.id === "octopus-feed-root"
        ) {
          continue;
        }
        scheduleEnhance();
        return;
      }
    });
    mo.observe(document.documentElement, { childList: true, subtree: true });
  }

  if (document.readyState === "loading") {
    document.addEventListener("DOMContentLoaded", init, { once: true });
  } else {
    init();
  }
})();
