// CORE-DOC-SOURCE-001-R1: real Chromium source navigation, JavaScript disabled.
// Expectations come from the reviewed record, the original Ada files and the
// native page headings, never from api/presentation.json. Every request
// outside the publication is aborted and fails the run.
// DOC_URL serves the site under a repository prefix (GitHub Pages layout);
// DOC_FILE_ROOT opens the same publication directly from disk (offline).
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {pathToFileURL} = require('node:url');
const {chromium} = require(process.env.PLAYWRIGHT_MODULE || 'playwright');

const root = path.resolve(__dirname, '..');
const record = JSON.parse(fs.readFileSync(path.join(root,
  'docs/enhancer-qualification/source-view-core-tensor-001-r1.json')));
const fileRoot = process.env.DOC_FILE_ROOT;
const base = fileRoot ? pathToFileURL(path.resolve(fileRoot)).href + '/' : process.env.DOC_URL;
assert.ok(base && base.endsWith('/'), 'set DOC_URL (ending in /) or DOC_FILE_ROOT');
const site = fileRoot ? path.resolve(fileRoot) : path.join(root, '_site');
const mode = fileRoot ? 'file' : 'http';
const evidence = process.env.DOC_EVIDENCE || path.join(root, 'obj/docs/browser-screenshots');
fs.mkdirSync(evidence, {recursive: true});

// Native package pages by heading, exactly as GNATdoc emitted them.
const apiPages = {}, titles = {};
for (const name of fs.readdirSync(path.join(site, 'api'))) {
  if (!/^[0-9a-f]{64}\.html$/.test(name)) continue;
  const heading = /<h1>([^<]+)<\/h1>/.exec(fs.readFileSync(path.join(site, 'api', name), 'utf8'));
  if (heading) { apiPages[heading[1].toLowerCase()] = name; titles[heading[1].toLowerCase()] = heading[1]; }
}
const stemOf = key => key.replaceAll('.', '-');
const sourceLines = file => {
  const text = fs.readFileSync(path.join(root, 'src', file), 'utf8');
  const parts = text.split('\n');
  return parts.slice(0, -1).map(l => l + '\n').concat(parts.at(-1) ? [parts.at(-1)] : []);
};
const packageLine = key => sourceLines(stemOf(key) + '.ads').findIndex(l =>
  new RegExp(`^\\s*package\\s+${titles[key].replaceAll('.', '\\.')}\\s+is\\b`, 'i').test(l)) + 1;

// [package, spec line or null, body form ('ordinary'|'expression') or null, description]
const probes = [
  ['opencv.core', 1242, 'ordinary', 'Clone (Mat) ordinary body'],
  ['opencv.core', 512, 'ordinary', 'second Clone overload'],
  ['opencv.core', null, 'expression', 'expression-function body'],
  ['opencv.core.persistence', null, 'ordinary', 'persistence operation'],
  ['opencv.core.sparse', null, 'ordinary', 'sparse operation'],
  ['opencv.core.uint8_vec3_access', null, 'ordinary', 'typed access'],
  ['opencv.core.float32_matx3x3_conversions', null, 'ordinary', 'matrix conversion'],
  ['opencv.core.tensors', 83, 'ordinary', 'tensor operation (Transpose_ND)'],
  ['opencv.core.tensors', 70, 'expression', 'tensor expression function (Is_Available)'],
  ['opencv.core.tensors', 45, null, 'tensor named number (Maximum_Rank)'],
  ['opencv', 184, null, 'specification expression function without .adb (Make_Scalar)'],
  ['opencv.core.vectors', null, null, 'bodyless generic template'],
  ['opencv.core.fixed_matrices', null, null, 'bodyless generic template'],
  ['opencv.core.uint8_vec3', null, null, 'generic instance specification'],
];

function pick(key, specLine, form) {
  const declarations = record.packages[key].declarations;
  const found = form === null
    ? (specLine ? declarations.find(d => d.line === specLine) : null)
    : declarations.find(d => d.body_kind === form && (!specLine || d.line === specLine));
  assert.ok(found !== undefined, `probe not in reviewed record: ${key} ${specLine} ${form}`);
  return found;
}

(async () => {
  const browser = await chromium.launch({headless: true});
  const results = {chromium: browser.version(), base, mode, journeys: [], backlinks: 0};
  try {
    for (const [width, colorScheme] of [[1280, 'light'], [390, 'dark']]) {
      const context = await browser.newContext({javaScriptEnabled: false, colorScheme,
        viewport: {width, height: 900}});
      const errors = [], blocked = [];
      await context.route('**/*', route => {
        const url = route.request().url();
        if (!url.startsWith(base)) { blocked.push(url); return route.abort(); }
        return route.continue();
      });
      const page = await context.newPage();
      page.on('pageerror', e => errors.push(e.message));
      page.on('console', m => { if (m.type() === 'error') errors.push(m.text()); });
      page.on('response', r => { if (r.status() >= 400) errors.push(`${r.status()} ${r.url()}`); });

      async function atLine(url, file, line) {
        assert.equal(page.url(), url);
        const target = page.locator(`#L${line}`);
        // The new URL can be visible before Chromium parses the destination line.
        await target.waitFor({state: 'attached'});
        assert.equal(await target.count(), 1);
        assert.equal(await target.textContent(), sourceLines(file)[line - 1]);
        assert.equal(await page.locator(`#L${line} .source-line-number`).getAttribute('aria-label'), `Line ${line}`);
        assert.ok(await page.locator('.source-code .ada-keyword').count() > 0, 'syntax highlighting');
        assert.ok(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth + 1));
      }
      let shot = null;
      async function backToApi(key) {
        if (shot) {
          // Representative evidence: the source page itself, with its backlink.
          await page.screenshot({path: path.join(evidence, `${shot}-source.png`)});
        }
        const link = page.getByRole('link', {name: 'Back to API documentation', exact: true});
        assert.equal(await link.count(), 1);
        await link.click();
        assert.equal(page.url(), new URL(`api/${apiPages[key]}`, base).href);
        assert.equal(await page.locator('h1').first().textContent(), titles[key]);
        results.backlinks += 1;
      }

      for (const [key, specLine, form, label] of probes) {
        const stem = stemOf(key);
        const entry = pick(key, specLine, form);
        const line = entry ? entry.line : packageLine(key);
        const api = new URL(`api/${apiPages[key]}${entry ? '#' + entry.anchor : ''}`, base).href;
        const heading = entry ? `h4[id="${entry.anchor}"]` : 'h1';
        const specUrl = n => new URL(`api/source/public/${stem}.ads.html#L${n}`, base).href;
        const bodyUrl = n => new URL(`api/source/public/${stem}.adb.html#L${n}`, base).href;
        const representative = (width === 1280 && form === 'expression') || (width === 390 && key === 'opencv');
        shot = representative ? `source-${mode}-${width}-${colorScheme}-nojs` : null;

        // API -> specification; reload; Back/Forward; return to the API.
        await page.goto(api);
        await page.locator(`${heading} + a.view-source`).click();
        await atLine(specUrl(line), stem + '.ads', line);
        await page.reload();
        await atLine(specUrl(line), stem + '.ads', line);
        await page.goBack();
        assert.equal(page.url(), api);
        await page.goForward();
        await atLine(specUrl(line), stem + '.ads', line);
        await backToApi(key);

        let bodyLine = null;
        if (entry && entry.body_line) {
          bodyLine = entry.body_line;
          await page.goto(api);
          await page.locator(`${heading} + a.view-source + a.view-source`).click();
          await atLine(bodyUrl(bodyLine), stem + '.adb', bodyLine);
          // Reciprocal body -> specification -> body via the correspondence list.
          await page.locator('details summary').click();
          await page.locator(`details li:has(a[href="#L${bodyLine}"]) a`).last().click();
          await atLine(specUrl(line), stem + '.ads', line);
          await page.locator('details summary').click();
          await page.locator(`details li:has(a[href="#L${line}"]) a`).last().click();
          await atLine(bodyUrl(bodyLine), stem + '.adb', bodyLine);
          // A body bookmark entered directly, then back to the API.
          await page.goto(bodyUrl(bodyLine));
          await atLine(bodyUrl(bodyLine), stem + '.adb', bodyLine);
          await backToApi(key);
        } else {
          // Specification bookmark entered directly; no fabricated body link.
          await page.goto(specUrl(line));
          await atLine(specUrl(line), stem + '.ads', line);
          if (!fs.existsSync(path.join(root, 'src', stem + '.adb')))
            assert.equal(await page.locator('nav[aria-label="Ada source correspondence"]').count(), 0);
          await backToApi(key);
        }
        if (representative)
          await page.screenshot({path: path.join(evidence, `${shot}-api-return.png`)});
        shot = null;
        results.journeys.push({width, colorScheme, javaScriptEnabled: false, label, key,
                               spec: specUrl(line), body: bodyLine && bodyUrl(bodyLine)});
      }
      assert.deepEqual(errors, []);
      assert.deepEqual(blocked, [], 'no network request outside the publication');
      await context.close();
    }
  } finally {
    await browser.close();
    fs.mkdirSync(path.join(root, 'obj/docs'), {recursive: true});
    fs.writeFileSync(path.join(root, `obj/docs/source-browser${mode === 'file' ? '-file' : ''}.json`),
                     JSON.stringify(results, null, 2) + '\n');
  }
  // Two source-to-API returns per journey: one from the specification, then
  // one from the body (or from a directly bookmarked specification).
  assert.equal(results.backlinks, 2 * results.journeys.length);
  assert.equal(results.journeys.length, 2 * probes.length);
  console.log(`Source navigation (${mode}, JavaScript disabled): ${results.journeys.length} journeys; ` +
              `${results.backlinks} source-to-API returns; Chromium ${results.chromium}`);
})().catch(error => { console.error(error); process.exitCode = 1; });
