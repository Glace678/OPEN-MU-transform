// Mirrors Android MobilePreferences.java: persists the server address and
// display/touch settings, writes the per-install config.ini that the native
// game reads via MU_CONFIG_FILE, and resolves the extracted data directory.
import { preferences } from '@kit.ArkData';
import { fileIo as fs } from '@kit.CoreFileKit';
import { display } from '@kit.ArkUI';
import BuildProfile from 'BuildProfile';
import { deriveCredentials } from './MobileIdentity';
import { writeTextSync } from './RawFileCopy';

// BuildConfig-style constants injected by DevEco from entry/build-profile.json5
// buildProfileFields (same values as the Android Gradle BuildConfig). The
// pairing key MUST match the GM app and the server.
export const MOBILE_PACKAGE_KEY: string = BuildProfile.MOBILE_PACKAGE_KEY;
export const DEFAULT_SERVER_ADDRESS: string = BuildProfile.DEFAULT_SERVER_ADDRESS;
export const GAME_PORT = 44406;

const PREFS = 'openmu-game';
const KEY_SERVER = 'server-address';
const KEY_FPS = 'fps';
const KEY_RENDER_SCALE = 'render-scale';
const KEY_UI_SCALE = 'ui-scale';
const KEY_SAFE_MARGIN = 'safe-margin';
const KEY_HANDEDNESS = 'handedness';
const KEY_TUTORIAL_VERSION = 'tutorial-version';
export const GAME_DATA_VERSION = 'harmony-1';

export class MobileConfig {
  // H-04: validate a server address as a real IPv4/hostname (no empty labels,
  // no leading/trailing hyphens, no leading-zero octets). Used both when the
  // settings screen writes a value and when config.ini is regenerated below.
  static isValidServerAddress(value: string): boolean {
    const v = (value ?? '').trim();
    if (v.length === 0) {
      return false;
    }
    const m = v.match(/^(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})$/);
    if (m) {
      for (let i = 1; i <= 4; i++) {
        const octet = m[i];
        if (octet.length > 1 && octet.startsWith('0')) {
          return false;
        }
        const n = Number(octet);
        if (Number.isNaN(n) || n < 0 || n > 255) {
          return false;
        }
      }
      return true;
    }
    if (v.endsWith('.')) {
      return false;
    }
    for (const label of v.split('.')) {
      if (label.length === 0 || label.length > 63) {
        return false;
      }
      if (!/^[A-Za-z0-9]([A-Za-z0-9-]*[A-Za-z0-9])?$/.test(label)) {
        return false;
      }
    }
    return true;
  }

  static async store(context: Context): Promise<preferences.Preferences> {
    return preferences.getPreferences(context, PREFS);
  }

  // Type-checked reads: a preference written by an older build (or by hand)
  // can hold the wrong primitive, and an unchecked cast would surface as NaN
  // or a bogus string deep inside the config writer. Fall back instead.
  static async getString(context: Context, key: string, fallback: string): Promise<string> {
    const store = await MobileConfig.store(context);
    const value = await store.get(key, fallback);
    return typeof value === 'string' ? value : fallback;
  }

  static async getNumber(context: Context, key: string, fallback: number): Promise<number> {
    const store = await MobileConfig.store(context);
    const value = await store.get(key, fallback);
    return typeof value === 'number' && Number.isFinite(value) ? value : fallback;
  }

  static async setString(context: Context, key: string, value: string): Promise<void> {
    const store = await MobileConfig.store(context);
    await store.put(key, value);
    await store.flush();
  }

  static async setNumber(context: Context, key: string, value: number): Promise<void> {
    const store = await MobileConfig.store(context);
    await store.put(key, value);
    await store.flush();
  }

  // The extracted data directory in the app sandbox (equivalent to Android's
  // filesDir/game-data).
  static dataRoot(context: Context): string {
    return context.filesDir + '/game-data';
  }

  static dataVersionMarkerPath(context: Context): string {
    return MobileConfig.dataRoot(context) + '/.openmu-data-version';
  }

  static writeDataVersionMarker(context: Context, root: string = MobileConfig.dataRoot(context)): void {
    const markerPath = root + '/.openmu-data-version';
    const out = fs.openSync(markerPath, fs.OpenMode.CREATE | fs.OpenMode.READ_WRITE | fs.OpenMode.TRUNC);
    try {
      writeTextSync(out.fd, GAME_DATA_VERSION + '\n');
    } finally {
      fs.closeSync(out);
    }
  }

  static isDataRootComplete(root: string): boolean {
    try {
      if (!fs.accessSync(root + '/Data')) {
        return false;
      }
      const marker = fs.openSync(root + '/.openmu-data-version', fs.OpenMode.READ_ONLY);
      try {
        return fs.readTextSync(marker.fd).trim().length > 0;
      } finally {
        fs.closeSync(marker);
      }
    } catch (error) {
      return false;
    }
  }

  static async isGameDataReady(context: Context): Promise<boolean> {
    const root = MobileConfig.dataRoot(context);
    if (!MobileConfig.isDataRootComplete(root)) {
      return false;
    }
    try {
      const marker = fs.openSync(MobileConfig.dataVersionMarkerPath(context), fs.OpenMode.READ_ONLY);
      try {
        return fs.readTextSync(marker.fd).trim() === GAME_DATA_VERSION;
      } finally {
        fs.closeSync(marker);
      }
    } catch (error) {
      return false;
    }
  }

  // Writes the config.ini consumed by the native GameConfig parser. Mirrors
  // Android MobilePreferences.writeConfig: the same section/key names
  // ([CONNECTION SETTINGS]/ServerIP, [Render]/FrameRateMode, [Input]/Handedness,
  // ...), merged into the shipped config instead of replacing it so the
  // [LOGIN]/[Audio] defaults from the data archive survive.
  static async writeConfig(context: Context): Promise<string> {
    const root = MobileConfig.dataRoot(context);
    fs.mkdirSync(root, true);

    const server = (await MobileConfig.getString(context, KEY_SERVER, DEFAULT_SERVER_ADDRESS))
      .replace(/[\r\n[\]=]/g, '').trim();
    // H-04: never bake an empty/malformed address into config.ini; fail loudly
    // so the settings screen can prompt the user instead of silently shipping a
    // broken client.
    if (!MobileConfig.isValidServerAddress(server)) {
      throw new Error('服务器地址无效：须为 IPv4 或主机名（空标签、首尾连字符、前导零不合法）');
    }
    const renderScale = await MobileConfig.getNumber(context, KEY_RENDER_SCALE, 100);
    const uiScale = await MobileConfig.getNumber(context, KEY_UI_SCALE, 100);
    const safeMargin = await MobileConfig.getNumber(context, KEY_SAFE_MARGIN, 3);
    const handedness = await MobileConfig.getString(context, KEY_HANDEDNESS, 'right');
    const fps = await MobileConfig.getString(context, KEY_FPS, '60');
    const followDisplay = fps === 'follow';
    const fixedFps = followDisplay ? 60 : (Number.parseInt(fps, 10) || 60);

    // Landscape pixel size of the active display (like Android realMetrics).
    let width = 1280;
    let height = 720;
    try {
      const d = display.getDefaultDisplaySync();
      width = Math.max(d.width, d.height);
      height = Math.min(d.width, d.height);
    } catch (e) {
      // Keep conservative fallbacks if the display service is unavailable.
    }

    const updates = new Map<string, Map<string, string>>();
    putIni(updates, 'Window', 'Width', width.toString());
    putIni(updates, 'Window', 'Height', height.toString());
    putIni(updates, 'Window', 'Windowed', '0');
    putIni(updates, 'CONNECTION SETTINGS', 'ServerIP', server);
    putIni(updates, 'CONNECTION SETTINGS', 'ServerPort', GAME_PORT.toString());
    putIni(updates, 'UI', 'ScalePercent', uiScale.toString());
    putIni(updates, 'UI', 'SafeMarginPercent', safeMargin.toString());
    putIni(updates, 'Render', 'FrameRateMode', followDisplay ? 'FollowDisplay' : 'Fixed');
    putIni(updates, 'Render', 'FrameRateLimit', fixedFps.toString());
    putIni(updates, 'Render', 'FrameRateLimitMilliHz', (fixedFps * 1000).toString());
    putIni(updates, 'Render', 'BackgroundFrameRate', '30');
    putIni(updates, 'Render', 'VSync', followDisplay ? '1' : '0');
    putIni(updates, 'Render', 'CoreProfile', '0');
    putIni(updates, 'Render', 'RenderScalePercent', renderScale.toString());
    putIni(updates, 'Render', 'EffectQuality', 'balanced');
    putIni(updates, 'Render', 'RenderLevel', '3');
    putIni(updates, 'Render', 'RenderAllEffects', '1');
    putIni(updates, 'Input', 'MobileTouchEnabled', '1');
    putIni(updates, 'Input', 'TouchOpacityPercent', '65');
    putIni(updates, 'Input', 'Handedness', handedness);
    putIni(updates, 'Haptics', 'Enabled', '1');

    const configPath = root + '/config.ini';
    let existing = '';
    try {
      const f = fs.openSync(configPath, fs.OpenMode.READ_ONLY);
      try {
        existing = fs.readTextSync(f.fd);
      } finally {
        fs.closeSync(f);
      }
    } catch (e) {
      existing = DEFAULT_CONFIG_INI;
    }

    // Write to a temp file and rename so a crash mid-write can't leave a
    // truncated config.ini (same atomic swap as Android).
    const merged = mergeIni(existing, updates);
    const pendingPath = root + '/config.ini.pending';
    const out = fs.openSync(pendingPath, fs.OpenMode.CREATE | fs.OpenMode.READ_WRITE | fs.OpenMode.TRUNC);
    try {
      writeTextSync(out.fd, merged);
    } finally {
      fs.closeSync(out);
    }
    fs.renameSync(pendingPath, configPath);
    return server;
  }

  // Returns the env vars injected before SDL_main starts (same values Android
  // GameActivity sets via nativeSetenv).
  static autoLoginEnv(server: string): Record<string, string> {
    if (server !== '127.0.0.1' && server.toLowerCase() !== 'localhost') {
      return {
        'MU_LOCAL_AUTO_LOGIN': '0',
        'MU_MOBILE_LOCAL_AUTO_LOGIN': '0',
        'MU_LOCAL_GAME_USERNAME': '',
        'MU_LOCAL_GAME_PASSWORD': ''
      };
    }
    const credentials = deriveCredentials(MOBILE_PACKAGE_KEY);
    return {
      'MU_LOCAL_AUTO_LOGIN': '1',
      'MU_MOBILE_LOCAL_AUTO_LOGIN': '1',
      'MU_LOCAL_GAME_USERNAME': credentials.username,
      'MU_LOCAL_GAME_PASSWORD': credentials.password
    };
  }

  static async tutorialSeen(context: Context): Promise<boolean> {
    const seen = await MobileConfig.getString(context, KEY_TUTORIAL_VERSION, '');
    return seen === GAME_DATA_VERSION;
  }
}

// Minimal config used when the data archive ships no config.ini yet. Mirrors
// Android MobilePreferences.defaultConfig. The UI locale is NOT forced here (or
// in the updates map): the player's saved Locale wins, exactly like Android.
const DEFAULT_CONFIG_INI =
  '[LOGIN]\nRememberMe=0\nSavePassword=0\nLanguage=Chs\n'
  + 'EncryptedUsername=\nEncryptedPassword=\n'
  + '[UI]\nLocale=zh-CN\n'
  + '[Audio]\nSoundVolume=5\nMusicVolume=5\n';

function putIni(updates: Map<string, Map<string, string>>, section: string,
  key: string, value: string): void {
  let sectionMap = updates.get(section);
  if (!sectionMap) {
    sectionMap = new Map<string, string>();
    updates.set(section, sectionMap);
  }
  sectionMap.set(key, value);
}

// Case-insensitively replaces the given section/key values in an existing INI
// file, appending any missing keys/sections. Mirrors Android
// MobilePreferences.mergeIni: the phone settings only override the keys they
// own, and everything else shipped in config.ini stays intact.
function mergeIni(source: string, updates: Map<string, Map<string, string>>): string {
  const lines = source.replace(/\r\n/g, '\n').split('\n');

  const canonicalSection = new Map<string, string>();
  const canonicalKeys = new Map<string, Map<string, string>>();
  updates.forEach((keys: Map<string, string>, section: string) => {
    const sectionLower = section.toLowerCase();
    canonicalSection.set(sectionLower, section);
    const keyMap = new Map<string, string>();
    keys.forEach((_v: string, key: string) => keyMap.set(key.toLowerCase(), key));
    canonicalKeys.set(sectionLower, keyMap);
  });

  const written = new Map<string, Set<string>>();
  const seenSections = new Set<string>();
  updates.forEach((_keys: Map<string, string>, section: string) => {
    written.set(section.toLowerCase(), new Set<string>());
  });

  const out: string[] = [];
  let current = '';

  const appendMissing = (sectionLower: string): void => {
    const canonical = canonicalSection.get(sectionLower);
    if (!canonical) {
      return;
    }
    const done = written.get(sectionLower);
    if (!done) {
      return;
    }
    updates.get(canonical)?.forEach((value: string, key: string) => {
      const keyLower = key.toLowerCase();
      if (!done.has(keyLower)) {
        out.push(key + '=' + value);
        done.add(keyLower);
      }
    });
  };

  for (const line of lines) {
    const trimmed = line.trim();
    if (trimmed.startsWith('[') && trimmed.endsWith(']') && trimmed.length > 2) {
      appendMissing(current);
      current = trimmed.substring(1, trimmed.length - 1).trim().toLowerCase();
      seenSections.add(current);
      out.push(line);
      continue;
    }
    const separator = trimmed.indexOf('=');
    const keys = canonicalKeys.get(current);
    if (separator <= 0 || !keys) {
      out.push(line);
      continue;
    }
    const keyLower = trimmed.substring(0, separator).trim().toLowerCase();
    const canonicalKey = keys.get(keyLower);
    if (!canonicalKey) {
      out.push(line);
      continue;
    }
    const canonical = canonicalSection.get(current);
    const value = canonical ? (updates.get(canonical)?.get(canonicalKey) ?? '') : '';
    out.push(canonicalKey + '=' + value);
    written.get(current)?.add(keyLower);
  }
  appendMissing(current);

  updates.forEach((_keys: Map<string, string>, section: string) => {
    const sectionLower = section.toLowerCase();
    if (seenSections.has(sectionLower)) {
      return;
    }
    out.push('[' + section + ']');
    appendMissing(sectionLower);
  });

  return out.join('\n');
}
