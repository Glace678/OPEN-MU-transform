// ArkTS port of the Android GM API client. It talks to the same
// /api/mobile-gm/* endpoints on the local OpenMU server and carries the
// X-OpenMU-Mobile-Key pairing header, so the server-side account and grants
// are identical across Android and HarmonyOS.
//
// 107-02 (mobile GM keychain): the value sent as X-OpenMU-Mobile-Key is the
// build-time-injected pairing secret. It currently doubles as the game login
// credential derivation seed on the game/PC builds -- the known weak point:
// anyone who extracts it from a built HAP gets BOTH the GM write API and the
// derived login account. This MUST be rotated and the duties split:
//   - login seed (game/PC MobileIdentity.deriveCredentials) -> server derives local account
//   - GM bearer  (this X-OpenMU-Mobile-Key header)           -> must become a short-lived,
//                                                               revocable pairing token
// Until the server and the Android/iOS clients are migrated, treat this as a
// LAN-trusted tool only. Never commit a real secret here: it is injected from
// entry/build-profile.json5 at build time, and the committed 43-'A' placeholder
// is rejected at runtime in the constructor below.
import http from '@ohos.net.http';

export interface CharacterOption {
  id: string;
  name: string;
  level: number;
  money: number; // -1 when the server did not report a balance
}

export interface ItemOption {
  group: number;
  number: number;
  name: string;
  maxLevel: number;
  canHaveSkill: boolean;
  canHaveLuck: boolean;
  canHaveAdditional: boolean;
  excellentCount: number;
  // The excellent option Numbers as reported by the server. They are not
  // necessarily 1..N, so masks must be built from these values.
  excellentNumbers: number[];
}

export interface StatusResult {
  accountName: string;
  // Whether a game server is started (the AdminPanel host can answer while the
  // game world is still offline).
  serverReady: boolean;
  characters: CharacterOption[];
}

export class ApiError extends Error {
  constructor(message: string) {
    super(message);
    this.name = 'ApiError';
  }
}

export class NotAuthorizedError extends ApiError {
  constructor(message: string) {
    super(message);
    this.name = 'NotAuthorizedError';
  }
}

function trimSlash(value: string): string {
  let result = (value ?? '').trim();
  while (result.endsWith('/')) {
    result = result.substring(0, result.length - 1);
  }
  return result;
}

function clean(value: string | undefined | null): string {
  return (value ?? '').trim();
}

// H-06: validate the GM base URL strictly. Reject userinfo, query, fragment,
// empty host and abnormal authority for BOTH schemes (the previous https branch
// accepted e.g. https://user:pass@evil.com). Public hosts must be HTTPS; plain
// HTTP is only allowed to loopback / RFC1918 private / link-local addresses.
// Parsed manually (no global URL dependency) for stable behaviour across SDKs.
export function isAllowedServerUrl(rawUrl: string): boolean {
  const value = (rawUrl ?? '').trim();
  const protocolMatch = value.match(/^([a-zA-Z][a-zA-Z0-9+.-]*):\/\//);
  if (!protocolMatch) {
    return false;
  }
  const protocol = protocolMatch[1].toLowerCase();
  if (protocol !== 'https' && protocol !== 'http') {
    return false;
  }
  const rest = value.substring(protocolMatch[0].length);
  // A server base URL may only contain scheme/host/optional port/path; reject any
  // query string or fragment so they cannot be injected into the request path.
  if (rest.includes('?') || rest.includes('#')) {
    return false;
  }
  const authority = rest.split('/')[0];
  if (authority.length === 0) {
    return false;
  }
  if (authority.includes('@')) {
    return false;
  }
  let host = '';
  if (authority.startsWith('[')) {
    const close = authority.indexOf(']');
    if (close <= 1) {
      return false;
    }
    const after = authority.substring(close + 1);
    if (after.length > 0 && !/^:\d+$/.test(after)) {
      return false;
    }
    host = authority.substring(1, close).toLowerCase();
  } else {
    const colon = authority.indexOf(':');
    if (colon !== -1 && authority.indexOf(':', colon + 1) !== -1) {
      return false;
    }
    if (colon !== -1 && !/^:\d+$/.test(authority.substring(colon))) {
      return false;
    }
    host = (colon === -1 ? authority : authority.substring(0, colon)).toLowerCase();
  }
  if (host.length === 0) {
    return false;
  }
  if (protocol === 'https') {
    return true;
  }
  if (host === 'localhost' || host === '127.0.0.1' || host === '::1') {
    return true;
  }
  const parts = host.split('.');
  if (parts.length !== 4) {
    return false;
  }
  const octets: number[] = [];
  for (const part of parts) {
    if (!/^(0|[1-9]\d{0,2})$/.test(part)) {
      return false;
    }
    const octet = Number(part);
    if (octet < 0 || octet > 255) {
      return false;
    }
    octets.push(octet);
  }
  const a = octets[0];
  const b = octets[1];
  return a === 10
    || (a === 172 && b >= 16 && b <= 31)
    || (a === 192 && b === 168)
    || (a === 169 && b === 254);
}

// True only when the URL targets the local device or a private/link-local
// address. A public HTTPS host still passes isAllowedServerUrl(), but the
// pairing key must not be sent there without an explicit user confirmation
// (mirrors Android MainActivity.confirmPublicServer).
export function isLocalServerUrl(rawUrl: string): boolean {
  const value = (rawUrl ?? '').trim();
  const protocolMatch = value.match(/^([a-zA-Z][a-zA-Z0-9+.-]*):\/\//);
  if (!protocolMatch) {
    return false;
  }
  const rest = value.substring(protocolMatch[0].length);
  const authority = rest.split(/[/?#]/)[0];
  let host = '';
  if (authority.startsWith('[')) {
    const close = authority.indexOf(']');
    if (close <= 1) {
      return false;
    }
    host = authority.substring(1, close).toLowerCase();
  } else {
    host = authority.split(':')[0].toLowerCase();
  }
  if (host === 'localhost' || host === '127.0.0.1' || host === '::1') {
    return true;
  }
  const parts = host.split('.');
  if (parts.length !== 4 || !parts.every((p: string) => /^(0|[1-9]\d{0,2})$/.test(p))) {
    return false;
  }
  const a = Number(parts[0]);
  const b = Number(parts[1]);
  return a === 10
    || (a === 172 && b >= 16 && b <= 31)
    || (a === 192 && b === 168)
    || (a === 169 && b === 254);
}

export function canonicalOrigin(rawUrl: string): string {
  const value = (rawUrl ?? '').trim();
  const protocolMatch = value.match(/^([a-zA-Z][a-zA-Z0-9+.-]*):\/\//);
  if (!protocolMatch) {
    return '';
  }
  const scheme = protocolMatch[1].toLowerCase();
  const rest = value.substring(protocolMatch[0].length);
  const authority = rest.split(/[/?#]/)[0];
  if (authority.length === 0 || authority.includes('@')) {
    return '';
  }
  if (authority.startsWith('[')) {
    const close = authority.indexOf(']');
    if (close <= 1) {
      return '';
    }
    const host = authority.substring(0, close + 1).toLowerCase();
    const after = authority.substring(close + 1);
    const defaultPort = scheme === 'https' ? ':443' : ':80';
    const port = after.length > 0 ? after : defaultPort;
    return `${scheme}://${host}${port}`;
  }
  const colon = authority.indexOf(':');
  const host = (colon === -1 ? authority : authority.substring(0, colon)).toLowerCase();
  const defaultPort = scheme === 'https' ? ':443' : ':80';
  const port = colon === -1 ? defaultPort : authority.substring(colon);
  return `${scheme}://${host}${port}`;
}

interface RawResponse {
  code: number;
  body: string;
  setCookie: string;
}

const ADMIN_COOKIE_NAME: string = 'OpenMU.AdminPanel.Auth';

function extractCookiePair(headers: Object | undefined): string {
  if (!headers || typeof headers !== 'object') {
    return '';
  }
  const record = headers as Record<string, Object>;
  for (const key of Object.keys(record)) {
    if (key.toLowerCase() !== 'set-cookie') {
      continue;
    }
    const raw = record[key];
    const values = Array.isArray(raw) ? raw : [raw];
    for (const value of values) {
      const match = String(value ?? '').match(/(?:^|,\s*)OpenMU\.AdminPanel\.Auth=([^;,\r\n]*)/);
      if (match) {
        return ADMIN_COOKIE_NAME + '=' + match[1].trim();
      }
    }
  }
  return '';
}

// The server reports the real option numbers because they are not necessarily
// 1..N; a fallback synthesizes 1..count for older servers.
function parseExcellentNumbers(item: Record<string, Object>, excellentCount: number): number[] {
  const raw = item['excellentOptionNumbers'];
  if (!Array.isArray(raw)) {
    const fallback: number[] = [];
    for (let index = 1; index <= excellentCount; index++) {
      fallback.push(index);
    }
    return fallback;
  }
  const numbers: number[] = [];
  for (const entry of raw) {
    const value = entry as number;
    if (typeof value === 'number' && Number.isInteger(value) && value >= 1 && value <= 31
      && !numbers.includes(value)) {
      numbers.push(value);
    }
  }
  numbers.sort((a: number, b: number) => a - b);
  return numbers;
}

export class MobileGmClient {
  private baseUrl: string;
  // 107-02: build-time-injected GM bearer (X-OpenMU-Mobile-Key). Rotate this; do
  // not reuse it as the login derivation seed (see header note).
  private packageKey: string;
  private sessionCookie: string;
  private onSessionCookie: ((cookie: string) => void) | undefined;

  constructor(baseUrl: string, packageKey: string, sessionCookie: string = '',
    onSessionCookie: ((cookie: string) => void) | undefined = undefined) {
    this.baseUrl = trimSlash(baseUrl);
    this.packageKey = packageKey;
    this.sessionCookie = clean(sessionCookie);
    this.onSessionCookie = onSessionCookie;
    // H-03: reject the committed 43-'A' build-profile placeholder so a build that
    // forgot to inject the real MOBILE_PACKAGE_KEY cannot talk to the server.
    if (/^A{43}$/.test(packageKey)) {
      throw new ApiError('MOBILE_PACKAGE_KEY 仍是构建占位值，请注入真实密钥');
    }
    // H-06: fail fast on a misconfigured base URL instead of silently connecting
    // to an attacker-controlled host embedded via userinfo.
    if (!isAllowedServerUrl(this.baseUrl)) {
      throw new ApiError('服务器地址不安全（仅允许 https 或局域网 http）');
    }
  }

  private async send(method: string, path: string, body?: string): Promise<RawResponse> {
    const request = http.createHttp();
    try {
      const headers: Record<string, string> = {
        'Accept': 'application/json',
        'X-OpenMU-Mobile-Key': this.packageKey,
        'X-OpenMU-Client': 'MobileGM'
      };
      if (this.sessionCookie.length > 0) {
        headers['Cookie'] = this.sessionCookie;
      }
      if (body !== undefined) {
        headers['Content-Type'] = 'application/json; charset=utf-8';
      }
      const response = await request.request(this.baseUrl + '/api/mobile-gm' + path, {
        method: method === 'GET' ? http.RequestMethod.GET : http.RequestMethod.POST,
        header: headers,
        extraData: body,
        connectTimeout: 7000,
        readTimeout: 10000
      });
      const text = typeof response.result === 'string'
        ? response.result
        : new TextDecoder().decode(response.result as ArrayBuffer);
      const renewed = extractCookiePair(response.header);
      if (renewed.length > 0) {
        this.sessionCookie = renewed.endsWith('=') ? '' : renewed;
        this.onSessionCookie?.(this.sessionCookie);
      }
      return {
        code: response.responseCode as number,
        body: text,
        setCookie: renewed
      };
    } catch (e) {
      throw new ApiError('无法连接服务器：' + ((e as Error).message ?? '网络错误'));
    } finally {
      request.destroy();
    }
  }

  async login(username: string, password: string, twoFactorCode: string = ''): Promise<string> {
    const payload = JSON.stringify({
      loginName: clean(username),
      password: password ?? '',
      code: clean(twoFactorCode)
    });
    const response = await this.send('POST', '/login', payload);
    if (response.code === 401 || response.code === 403) {
      const message = this.extractMessage(response.body);
      throw new NotAuthorizedError(message || '管理员用户名、密码或两步验证码错误');
    }
    if (response.code < 200 || response.code >= 300) {
      const message = this.extractMessage(response.body);
      throw new ApiError('登录失败 HTTP ' + response.code + (message ? '：' + message : ''));
    }
    let challenge: Record<string, Object>;
    try {
      challenge = JSON.parse(response.body) as Record<string, Object>;
    } catch (error) {
      throw new ApiError('服务器返回了无效登录 JSON');
    }
    if (!challenge || typeof challenge !== 'object' || Array.isArray(challenge)) {
      throw new ApiError('服务器返回了无效登录对象');
    }
    if (challenge['twoFactorRequired'] === true) {
      throw new ApiError('需要两步验证，请输入当前验证码后重试');
    }
    if (response.setCookie.length === 0 || response.setCookie.endsWith('=')) {
      throw new ApiError('登录响应未返回管理员会话 Cookie');
    }
    this.sessionCookie = response.setCookie;
    return response.setCookie;
  }

  private async requestJson(method: string, path: string, body?: string): Promise<Object | null> {
    const response = await this.send(method, path, body);
    if (response.code === 401 || response.code === 403) {
      const message = this.extractMessage(response.body);
      throw new NotAuthorizedError(message || '管理员会话未登录或已过期');
    }
    if (response.code < 200 || response.code >= 300) {
      const message = this.extractMessage(response.body);
      throw new ApiError('服务器返回 HTTP ' + response.code + (message ? '：' + message : ''));
    }
    if (response.body.trim().length === 0) {
      return {};
    }
    try {
      return JSON.parse(response.body) as Object;
    } catch (e) {
      throw new ApiError('服务器返回了无效 JSON');
    }
  }

  private extractMessage(body: string): string {
    try {
      const parsed = JSON.parse(body) as Record<string, Object>;
      return clean(parsed['message'] as string ?? parsed['error'] as string);
    } catch (e) {
      return '';
    }
  }

  private async unwrapGrant(method: string, path: string, body: string, defaultMessage: string): Promise<string> {
    const root = await this.requestJson(method, path, body) as Record<string, Object> | null;
    let message = defaultMessage;
    if (root) {
      const returned = clean(root['message'] as string);
      if ('success' in root && !root['success']) {
        throw new ApiError(returned.length > 0 ? returned : '服务器拒绝了操作');
      }
      if (returned.length > 0) {
        message = returned;
      }
    }
    return message;
  }

  async loadStatus(): Promise<StatusResult> {
    const root = await this.requestJson('GET', '/status') as Record<string, Object>;
    let accountName = clean(root['accountName'] as string);
    if (accountName.length === 0) {
      const localAccount = root['localAccount'];
      if (localAccount && typeof localAccount === 'object') {
        const account = localAccount as Record<string, string>;
        accountName = clean(account['loginName'] ?? account['name']);
      } else if (typeof localAccount === 'string') {
        accountName = clean(localAccount);
      }
    }
    if (accountName.length === 0) {
      accountName = clean((root['account'] as string) ?? (root['loginName'] as string));
    }

    let array = root['onlineCharacters'] as Object[] | undefined;
    if (!array) {
      array = root['characters'] as Object[] | undefined;
    }
    if (!array) {
      throw new ApiError('服务器状态响应缺少在线角色列表');
    }

    const characters: CharacterOption[] = [];
    for (const entry of array) {
      const character = entry as Record<string, Object>;
      const id = clean((character['characterId'] as string) ?? (character['id'] as string));
      const name = clean((character['name'] as string) ?? (character['characterName'] as string));
      if (id.length > 0 && name.length > 0) {
        characters.push({
          id,
          name,
          level: (character['level'] as number) ?? 0,
          money: (character['money'] as number) ?? -1
        });
      }
    }
    return { accountName, serverReady: root['serverReady'] === true, characters };
  }

  async searchItems(query: string): Promise<ItemOption[]> {
    const encoded = encodeURIComponent((query ?? '').trim());
    const root = await this.requestJson('GET', '/items?q=' + encoded);
    let array: Object[];
    if (Array.isArray(root)) {
      array = root as Object[];
    } else {
      array = ((root as Record<string, Object>)['items'] as Object[]) ?? [];
    }
    const items: ItemOption[] = [];
    for (const entry of array) {
      const item = entry as Record<string, Object>;
      const group = item['group'] as number;
      const number = item['number'] as number;
      if (group === undefined || number === undefined) {
        continue;
      }
      const name = clean((item['name'] as string) ?? (item['displayName'] as string));
      if (name.length === 0) {
        continue;
      }
      items.push({
        group,
        number,
        name,
        maxLevel: Math.max(0, Math.min(255, (item['maxLevel'] as number) ?? 15)),
        canHaveSkill: (item['hasSkill'] as boolean) ?? false,
        canHaveLuck: (item['canHaveLuck'] as boolean) ?? false,
        canHaveAdditional: (item['canHaveAdditionalOption'] as boolean)
          ?? (item['canHaveAdditional'] as boolean) ?? false,
        excellentCount: Math.max(0, Math.min(31,
          (item['excellentOptionCount'] as number) ?? (item['excellentCount'] as number) ?? 0)),
        excellentNumbers: parseExcellentNumbers(item, Math.max(0, Math.min(31,
          (item['excellentOptionCount'] as number) ?? (item['excellentCount'] as number) ?? 0)))
      });
    }
    return items;
  }

  async grantItem(request: {
    requestId: string; characterId: string; group: number; number: number;
    level: number; quantity: number; hasSkill: boolean; hasLuck: boolean;
    additionalOptionLevel: number; excellentMask: number;
  }): Promise<string> {
    const body = JSON.stringify(request);
    return this.unwrapGrant('POST', '/grant-item', body, '物品已成功发放');
  }

  async grantZen(request: { requestId: string; characterId: string; amount: number }): Promise<string> {
    const body = JSON.stringify(request);
    return this.unwrapGrant('POST', '/grant-zen', body, '金币已成功发放');
  }
}

export function randomUuid(): string {
  // RFC4122 version 4 UUID. The idempotency key only needs to be unique per
  // button press, so Math.random is sufficient here.
  const bytes = new Uint8Array(16);
  for (let i = 0; i < bytes.length; i++) {
    bytes[i] = Math.floor(Math.random() * 256);
  }
  bytes[6] = (bytes[6] & 0x0f) | 0x40;
  bytes[8] = (bytes[8] & 0x3f) | 0x80;
  const hex: string[] = [];
  for (let i = 0; i < bytes.length; i++) {
    hex.push(bytes[i].toString(16).padStart(2, '0'));
  }
  return `${hex.slice(0, 4).join('')}-${hex.slice(4, 6).join('')}-${hex.slice(6, 8).join('')}-${hex.slice(8, 10).join('')}-${hex.slice(10, 16).join('')}`;
}
