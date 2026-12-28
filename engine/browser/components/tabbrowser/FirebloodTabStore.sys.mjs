/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

const STORE_FILENAME = "fireblood-tab-store.json";
const STORE_TOPIC = "fireblood-tab-store-changed";
const STORE_VERSION = 1;
const MAX_GROUPS = 500;
const MAX_ITEMS_PER_GROUP = 200;
const MAX_FAVICON_LEN = 16384;
const ALLOWED_PROTOCOLS = new Set(["http:", "https:", "file:"]);

function createEmptyStore() {
  return { version: STORE_VERSION, groups: Object.create(null) };
}

function normalizeUrl(rawUrl) {
  if (typeof rawUrl !== "string" || !rawUrl.trim()) {
    return null;
  }
  let parsed;
  try {
    parsed = new URL(rawUrl.trim());
  } catch {
    return null;
  }
  if (!ALLOWED_PROTOCOLS.has(parsed.protocol)) {
    return null;
  }
  return parsed.href;
}

function sanitizeFavicon(rawIcon) {
  if (typeof rawIcon !== "string" || !rawIcon || rawIcon.length > MAX_FAVICON_LEN) {
    return "";
  }
  const lower = rawIcon.trim().toLowerCase();
  if (
    lower.startsWith("https://") ||
    lower.startsWith("http://") ||
    lower.startsWith("chrome://") ||
    lower.startsWith("page-icon:") ||
    lower.startsWith("data:image/")
  ) {
    return rawIcon.trim();
  }
  return "";
}

function sanitizeTitle(rawTitle, fallbackUrl) {
  if (typeof rawTitle === "string" && rawTitle.trim()) {
    return rawTitle.trim().slice(0, 300);
  }
  return fallbackUrl;
}

const SITE_NAMES = {
  "music.youtube.com": "YouTube Music",
  "youtube.com": "YouTube",
  "youtu.be": "YouTube",
  "github.com": "GitHub",
  "x.com": "X",
  "twitter.com": "X",
  "open.spotify.com": "Spotify",
  "spotify.com": "Spotify",
  "mail.proton.me": "Proton Mail",
  "drive.proton.me": "Proton Drive",
  "proton.me": "Proton",
  "reddit.com": "Reddit",
  "discord.com": "Discord",
  "twitch.tv": "Twitch",
  "gemini.google.com": "Gemini",
  "docs.google.com": "Google Docs",
  "mail.google.com": "Gmail",
  "wikipedia.org": "Wikipedia",
  "stackoverflow.com": "Stack Overflow",
};

function siteNameForUrl(rawUrl) {
  let host = "";
  try {
    host = new URL(rawUrl).hostname.toLowerCase().replace(/^(www|m)\./, "");
  } catch {
    return "";
  }
  if (!host) {
    return "";
  }
  if (SITE_NAMES[host]) {
    return SITE_NAMES[host];
  }
  for (const [domain, label] of Object.entries(SITE_NAMES)) {
    if (host.endsWith("." + domain)) {
      return label;
    }
  }
  const parts = host.split(".").filter(Boolean);
  const base = parts.length >= 2 ? parts[parts.length - 2] : parts[0];
  if (!base) {
    return "";
  }
  return base.charAt(0).toUpperCase() + base.slice(1);
}

function autoNameFromEntries(entries) {
  if (!Array.isArray(entries) || entries.length === 0) {
    return "Saved group";
  }
  const names = [];
  const seen = new Set();
  for (const e of entries) {
    const sn = siteNameForUrl(e?.url || "");
    if (sn && !seen.has(sn)) {
      seen.add(sn);
      names.push(sn);
    }
  }
  if (names.length === 1) {
    return names[0];
  }
  if (names.length === 2) {
    return names[0] + " & " + names[1];
  }
  if (names.length > 2) {
    return names[0] + ", " + names[1] + " +" + (names.length - 2);
  }
  const firstTitle = (entries[0]?.title || "").trim();
  return firstTitle ? firstTitle.slice(0, 28) : "Saved group";
}

function sanitizeStoreData(raw) {
  const clean = createEmptyStore();
  if (!raw || typeof raw !== "object" || !raw.groups || typeof raw.groups !== "object") {
    return clean;
  }
  for (const [groupId, record] of Object.entries(raw.groups)) {
    if (!groupId || !record || typeof record !== "object") {
      continue;
    }
    const items = [];
    const seen = new Set();
    if (Array.isArray(record.items)) {
      for (const entry of record.items) {
        if (!entry || typeof entry !== "object") {
          continue;
        }
        const url = normalizeUrl(entry.url);
        if (!url || seen.has(url)) {
          continue;
        }
        seen.add(url);
        items.push({
          url,
          title: sanitizeTitle(entry.title, url),
          favicon: sanitizeFavicon(entry.favicon),
          addedAt: Number.isFinite(entry.addedAt) ? entry.addedAt : Date.now(),
        });
        if (items.length >= MAX_ITEMS_PER_GROUP) {
          break;
        }
      }
    }
    if (items.length === 0) {
      continue;
    }
    const rawName = typeof record.name === "string" ? record.name.trim().slice(0, 200) : "";
    clean.groups[groupId] = {
      name: rawName || autoNameFromEntries(items),
      color: typeof record.color === "string" ? record.color.slice(0, 32) : "",
      updatedAt: Number.isFinite(record.updatedAt) ? record.updatedAt : Date.now(),
      items,
    };
  }
  return clean;
}

export const FirebloodTabStore = {
  TOPIC: STORE_TOPIC,
  _data: null,
  _loadPromise: null,
  _writeQueue: Promise.resolve(),

  get storePath() {
    return PathUtils.join(PathUtils.profileDir, STORE_FILENAME);
  },

  isStorableUrl(rawUrl) {
    return normalizeUrl(rawUrl) !== null;
  },

  autoNameEntries(entries) {
    return autoNameFromEntries(entries);
  },

  async ensureLoaded() {
    if (this._data) {
      return this._data;
    }
    if (!this._loadPromise) {
      this._loadPromise = (async () => {
        try {
          const raw = await IOUtils.readJSON(this.storePath);
          this._data = sanitizeStoreData(raw);
        } catch {
          this._data = createEmptyStore();
        }
        return this._data;
      })();
    }
    return this._loadPromise;
  },

  _pruneGroups() {
    const keys = Object.keys(this._data.groups);
    if (keys.length <= MAX_GROUPS) {
      return;
    }
    keys.sort((a, b) => {
      const ta = this._data.groups[a]?.updatedAt || 0;
      const tb = this._data.groups[b]?.updatedAt || 0;
      return ta - tb;
    });
    const toRemove = keys.length - MAX_GROUPS;
    for (let i = 0; i < toRemove; i++) {
      delete this._data.groups[keys[i]];
    }
  },

  _save() {
    const path = this.storePath;
    const payload = {
      version: STORE_VERSION,
      groups: this._data ? this._data.groups : Object.create(null),
    };
    this._writeQueue = this._writeQueue
      .catch(() => {})
      .then(async () => {
        try {
          await IOUtils.writeJSON(path, payload, { tmpPath: `${path}.tmp` });
        } catch (err) {
          console.error("FirebloodTabStore: failed to write store", err);
        }
      });
    return this._writeQueue;
  },

  _notify(groupId) {
    try {
      Services.obs.notifyObservers(null, STORE_TOPIC, groupId || "");
    } catch {}
  },

  getAllGroupsSync() {
    if (!this._data) {
      return [];
    }
    return Object.entries(this._data.groups)
      .map(([id, record]) => ({
        id,
        name: record.name || "",
        color: record.color || "",
        updatedAt: record.updatedAt || 0,
        items: record.items.map(item => ({ ...item })),
      }))
      .sort((a, b) => b.updatedAt - a.updatedAt);
  },

  async getAllGroups() {
    await this.ensureLoaded();
    return this.getAllGroupsSync();
  },

  getItemsSync(groupId) {
    if (!this._data || !groupId) {
      return [];
    }
    const record = this._data.groups[groupId];
    return record ? record.items.map(item => ({ ...item })) : [];
  },

  async getItems(groupId) {
    if (!groupId) {
      return [];
    }
    await this.ensureLoaded();
    return this.getItemsSync(groupId);
  },

  async addItem(groupId, entry, meta = {}) {
    const result = await this.addItems(groupId, entry ? [entry] : [], meta);
    return {
      added: result.added > 0,
      updated: result.updated > 0,
      items: result.items,
    };
  },

  async addItems(groupId, entries, meta = {}) {
    if (!groupId || !Array.isArray(entries) || entries.length === 0) {
      return { added: 0, updated: 0, items: await this.getItems(groupId) };
    }
    await this.ensureLoaded();
    let record = this._data.groups[groupId];
    if (!record) {
      record = {
        name: typeof meta.name === "string" ? meta.name.slice(0, 200) : "",
        color: typeof meta.color === "string" ? meta.color.slice(0, 32) : "",
        updatedAt: Date.now(),
        items: [],
      };
    }

    let added = 0;
    let updated = 0;
    const now = Date.now();
    for (const entry of entries) {
      const url = normalizeUrl(entry?.url);
      if (!url) {
        continue;
      }
      const title = sanitizeTitle(entry?.title, url);
      const favicon = sanitizeFavicon(entry?.favicon);
      const existing = record.items.find(item => item.url === url);
      if (existing) {
        if (title !== existing.title || (favicon && favicon !== existing.favicon)) {
          existing.title = title;
          if (favicon) {
            existing.favicon = favicon;
          }
          existing.addedAt = now;
          updated += 1;
        }
      } else if (record.items.length < MAX_ITEMS_PER_GROUP) {
        record.items.unshift({ url, title, favicon, addedAt: now });
        added += 1;
      }
    }

    if (typeof meta.name === "string" && meta.name.trim()) {
      record.name = meta.name.trim().slice(0, 200);
    } else if (!record.name || !record.name.trim()) {
      record.name = autoNameFromEntries(record.items);
    }
    if (typeof meta.color === "string") {
      record.color = meta.color.slice(0, 32);
    }

    if (added > 0 || updated > 0 || !(groupId in this._data.groups)) {
      if (record.items.length > 0) {
        record.updatedAt = now;
        this._data.groups[groupId] = record;
        this._pruneGroups();
        await this._save();
        this._notify(groupId);
      }
    }

    return { added, updated, items: this.getItemsSync(groupId) };
  },

  async removeItem(groupId, rawUrl) {
    if (!groupId) {
      return [];
    }
    const url = normalizeUrl(rawUrl);
    if (!url) {
      return this.getItems(groupId);
    }
    await this.ensureLoaded();
    const record = this._data.groups[groupId];
    if (!record) {
      return [];
    }
    const next = record.items.filter(item => item.url !== url);
    if (next.length === record.items.length) {
      return this.getItemsSync(groupId);
    }
    if (next.length === 0) {
      delete this._data.groups[groupId];
    } else {
      record.items = next;
      record.updatedAt = Date.now();
    }
    await this._save();
    this._notify(groupId);
    return this.getItemsSync(groupId);
  },

  async updateGroupMeta(groupId, meta = {}) {
    if (!groupId) {
      return;
    }
    await this.ensureLoaded();
    const record = this._data.groups[groupId];
    if (!record) {
      return;
    }
    let changed = false;
    if (typeof meta.name === "string" && record.name !== meta.name.slice(0, 200)) {
      record.name = meta.name.slice(0, 200);
      changed = true;
    }
    if (typeof meta.color === "string" && record.color !== meta.color.slice(0, 32)) {
      record.color = meta.color.slice(0, 32);
      changed = true;
    }
    if (changed) {
      record.updatedAt = Date.now();
      await this._save();
      this._notify(groupId);
    }
  },

  async deleteGroup(groupId) {
    if (!groupId) {
      return;
    }
    await this.ensureLoaded();
    if (!(groupId in this._data.groups)) {
      return;
    }
    delete this._data.groups[groupId];
    await this._save();
    this._notify(groupId);
  },
};
