'use strict';
// Runs production ArkTS logic through TypeScript's parser. This is not an ArkTS/HAP build.
const { test } = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const ts = require('typescript');
const root = path.join(__dirname, '..', '..');
const game = path.join(root, 'harmony-game/entry/src/main/ets');
const gm = path.join(root, 'harmony-gm/entry/src/main/ets/model/MobileGmClient.ets');

function loadTypescript(file, names, argumentsNames = [], argumentsValues = []) {
  const source = fs.readFileSync(file, 'utf8').replace(/^import .*;\s*$/mg, '');
  const transpiled = ts.transpileModule(source.replace(/^export\s+/mg, ''), {
    compilerOptions: { target: ts.ScriptTarget.ES2022, module: ts.ModuleKind.CommonJS },
    reportDiagnostics: true
  });
  assert.equal(transpiled.diagnostics.filter(item => item.category === ts.DiagnosticCategory.Error).length, 0);
  const javascript = transpiled.outputText;
  return new Function(...argumentsNames, `${javascript}\nreturn {${names.join(',')}};`)(...argumentsValues);
}
const { DataRootUpgrade } = loadTypescript(path.join(game, 'mobile/DataRootUpgrade.ets'), ['DataRootUpgrade']);

function fixture(action) {
  const parent = fs.mkdtempSync(path.join(os.tmpdir(), 'openmu-upgrade-'));
  const target = path.join(parent, 'game-data');
  const files = {
    exists: name => fs.existsSync(name),
    ready: name => fs.existsSync(path.join(name, 'Data')) &&
      fs.existsSync(path.join(name, '.openmu-data-version')),
    rename: (from, to) => fs.renameSync(from, to),
    remove: name => fs.rmSync(name, { recursive: true })
  };
  const complete = (name, value) => {
    fs.mkdirSync(path.join(name, 'Data'), { recursive: true });
    fs.writeFileSync(path.join(name, '.openmu-data-version'), value);
    fs.writeFileSync(path.join(name, 'config.ini'), `config-${value}`);
  };
  try { action(target, files, complete); }
  finally { fs.rmSync(parent, { recursive: true, force: true }); }
}

test('publication installs a marked staging root before removing the backup', () => fixture((target, files, put) => {
  put(target, 'old'); put(target + '.staging', 'new');
  new DataRootUpgrade(target, files).publish();
  assert.equal(fs.readFileSync(path.join(target, '.openmu-data-version'), 'utf8'), 'new');
  assert.equal(files.exists(target + '.backup'), false);
}));

test('unmarked staging never replaces an existing complete root', () => fixture((target, files, put) => {
  put(target, 'old'); fs.mkdirSync(target + '.staging');
  assert.throws(() => new DataRootUpgrade(target, files).publish());
  assert.equal(fs.readFileSync(path.join(target, 'config.ini'), 'utf8'), 'config-old');
}));

for (const partial of [false, true]) {
  test(`crash recovery preserves backup with partial-root=${partial}`, () => fixture((target, files, put) => {
    put(target + '.backup', 'old');
    if (partial) fs.mkdirSync(target);
    new DataRootUpgrade(target, files).recover();
    assert.equal(fs.readFileSync(path.join(target, 'config.ini'), 'utf8'), 'config-old');
  }));
}

test('failure between directory renames restores the complete old root', () => fixture((target, files, put) => {
  put(target, 'old'); put(target + '.staging', 'new');
  const rename = files.rename;
  files.rename = (from, to) => {
    if (from === target + '.staging') throw new Error('injected publication failure');
    rename(from, to);
  };
  assert.throws(() => new DataRootUpgrade(target, files).publish(), /injected/);
  assert.equal(fs.readFileSync(path.join(target, 'config.ini'), 'utf8'), 'config-old');
}));

test('failed backup cleanup does not undo an already verified publication', () => fixture((target, files, put) => {
  put(target, 'old'); put(target + '.staging', 'new');
  files.remove = () => { throw new Error('injected cleanup failure'); };
  new DataRootUpgrade(target, files).publish();
  assert.equal(files.ready(target), true);
  assert.equal(files.ready(target + '.backup'), true);
}));

const cookieName = 'OpenMU.AdminPanel.Auth';
function networkFixture(responses) {
  const headers = [];
  const http = { RequestMethod: { GET: 'GET', POST: 'POST' }, createHttp: () => ({
    request: async (url, options) => { headers.push(options.header); return responses.shift(); }, destroy() {}
  }) };
  return { headers, ...loadTypescript(gm, ['MobileGmClient', 'extractCookiePair'], ['http'], [http]) };
}

test('only the admin cookie is selected, including when it is not the first Set-Cookie', () => {
  const { extractCookiePair } = networkFixture([]);
  assert.equal(extractCookiePair({ 'Set-Cookie': ['other=1; HttpOnly', `${cookieName}=new; HttpOnly`] }),
    `${cookieName}=new`);
  assert.equal(extractCookiePair({ 'set-cookie': `other=x; Expires=Wed, 01 Jan 2030, ${cookieName}=renewed; Path=/` }),
    `${cookieName}=renewed`);
  assert.equal(extractCookiePair({ 'set-cookie': 'unrelated=1' }), '');
});

test('the login JSON challenge is reported before requiring a session cookie', async () => {
  const { MobileGmClient } = networkFixture([{ responseCode: 200, result: '{ "twoFactorRequired" : true }', header: {} }]);
  await assert.rejects(new MobileGmClient('http://127.0.0.1:5080', 'B'.repeat(43)).login('test', 'unused'),
    /两步验证/);
});

test('renewals update the next request and the page session callback', async () => {
  const response = cookie => ({ responseCode: 200, result: '{"characters":[],"serverReady":false,"accountName":"local"}', header: { 'Set-Cookie': cookie } });
  const { MobileGmClient, headers } = networkFixture([response(`${cookieName}=renewed; HttpOnly`), response('')]);
  const received = [];
  const client = new MobileGmClient('http://127.0.0.1:5080', 'B'.repeat(43), `${cookieName}=old`,
    cookie => received.push(cookie));
  await client.loadStatus(); await client.loadStatus();
  assert.deepEqual(received, [`${cookieName}=renewed`]);
  assert.equal(headers[0].Cookie, `${cookieName}=old`);
  assert.equal(headers[1].Cookie, `${cookieName}=renewed`);
});

function readMethod(file, marker) {
  const source = fs.readFileSync(file, 'utf8');
  const start = source.indexOf(marker);
  assert.ok(start >= 0);
  const open = source.indexOf('{', start);
  let depth = 0;
  for (let end = open; end < source.length; end++) {
    if (source[end] === '{') depth++;
    if (source[end] === '}' && --depth === 0) return source.slice(open, end + 1);
  }
  throw new Error('Unterminated production method');
}

for (const launch of [false, true]) {
  test(`tutorial completion launches only for a prepared start: launch=${launch}`, async () => {
    const body = readMethod(path.join(game, 'pages/Bootstrap.ets'), 'private async closeTutorial');
    const calls = [];
    const close = new Function('MobileConfig', 'getContext', 'GAME_DATA_VERSION', 'router',
      `return async function() ${body};`)({ setString: async () => {} }, () => ({}), 'current',
      { replaceUrl: value => calls.push(value.url) });
    const state = { ready: true, launchAfterTutorial: launch, showTutorial: true };
    await close.call(state);
    assert.equal(calls.length, launch ? 1 : 0);
    assert.equal(state.launchAfterTutorial, false);
    assert.equal(state.showTutorial, false);
  });
}

test('Bootstrap writes the version marker in staging, never after replacing the data root', () => {
  const source = fs.readFileSync(path.join(game, 'pages/Bootstrap.ets'), 'utf8');
  const prepare = readMethod(path.join(game, 'pages/Bootstrap.ets'), 'private async prepareData');
  assert.ok(prepare.indexOf('writeDataVersionMarker(context, staging)') < prepare.indexOf('.publish()'));
  assert.ok(!prepare.includes('rmdirSync(backup)'));
  assert.ok(source.includes('this.launchAfterTutorial = true;'));
});
