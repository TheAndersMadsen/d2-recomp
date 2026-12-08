// Persistent SDK client for one authored fixture. All evidence stays in build/.
import { createRequire } from 'node:module';
import { readFileSync, writeFileSync, readdirSync, existsSync, realpathSync, openSync, closeSync, lstatSync } from 'node:fs';
import { join, relative, isAbsolute, dirname, basename } from 'node:path';
import { pathToFileURL, fileURLToPath } from 'node:url';
import { createHash } from 'node:crypto';

const config = JSON.parse(readFileSync(process.argv[2], 'utf8'));
const root = realpathSync(join(dirname(fileURLToPath(import.meta.url)), '../..'));
if (realpathSync(config.root) !== root) throw new Error('probe configuration points to another project');
const build = realpathSync(join(config.root, 'build'));
for (const field of ['package', 'binary', 'tmp', 'report', 'stderr']) {
  // Reject a dangling leaf symlink rather than following it while creating a file.
  try { if (lstatSync(config[field]).isSymbolicLink()) throw new Error('probe leaf symlink rejected'); }
  catch (error) { if (error.code !== 'ENOENT') throw error; }
  const target = existsSync(config[field]) ? realpathSync(config[field]) :
    join(realpathSync(dirname(config[field])), basename(config[field]));
  const rel = relative(build, target);
  if (rel === '..' || rel.startsWith('../') || isAbsolute(rel)) throw new Error('probe path outside build');
  config[field] = target;
}
// Ghidra rejects project paths with a '.t3' component. On Linux this descriptor
// alias names the same owned build/ directory without creating an external link.
const tmpDescriptor = process.platform === 'linux' ? openSync(config.tmp, 'r') : null;
const tmpAlias = tmpDescriptor === null ? config.tmp : `/proc/${process.pid}/fd/${tmpDescriptor}`;
if (realpathSync(tmpAlias) !== config.tmp) throw new Error('temporary directory alias mismatch');
const require = createRequire(join(config.package, 'package.json'));
const { Client } = await import(pathToFileURL(require.resolve('@modelcontextprotocol/client')));
const { StdioClientTransport } = await import(pathToFileURL(require.resolve('@modelcontextprotocol/client/stdio')));
const report = { fixture_sha256: config.fixture_sha256, patch_sha256: config.patch_sha256,
  launcher_sha256: config.launcher_sha256, probe_sha256: config.probe_sha256,
  temporary_directory: config.tmp, temporary_directory_alias: tmpAlias, calls: {}, passed: false };
const client = new Client({ name: 'd2-recomp-rea-fixture', version: '1' });
const probeEnv = { ...process.env, TMPDIR: tmpAlias, REA_ANALYSIS_PROVIDER: 'ghidra', REA_LOG_LEVEL: 'info' };
delete probeEnv.HOPPER_TARGET_PATH;
delete probeEnv.HOPPER_TARGET_KIND;
const transport = new StdioClientTransport({ command: process.execPath,
  args: [join(config.package, 'scripts/rea.mjs'), 'mcp'], cwd: config.root,
  env: probeEnv, stderr: 'pipe' });
let stderr = '';
transport.stderr?.on('data', chunk => { stderr += chunk.toString(); });
let connected = false;
let closePromise;
let owned = [];
let session;
function procGroup(pid) {
  try {
    const raw = readFileSync(`/proc/${pid}/stat`, 'utf8');
    return Number(raw.slice(raw.lastIndexOf(')') + 2).split(' ')[2]);
  } catch { return null; }
}
function ownedProcesses() {
  return owned.flatMap(owner => readdirSync('/proc').filter(name => /^\d+$/.test(name))
    .filter(pid => procGroup(pid) === owner.process_group_id).map(pid => Number(pid)));
}
function collectOwned() {
  for (const name of readdirSync(config.tmp)) {
    const record = join(config.tmp, name, 'ownership.json');
    if (!name.startsWith('rea-ghidra-') || !existsSync(record)) continue;
    const owner = JSON.parse(readFileSync(record, 'utf8'));
    // Ownership files must describe the detached process group created by REA.
    const lineage = session?.analysis_run?.process_lineage?.snapshots?.find(item => item.provider.id === 'ghidra')?.observation;
    if (owner.ownership_kind !== 'posix-process-group' || !Number.isSafeInteger(owner.pid) || owner.pid <= 0 ||
      owner.pid !== owner.process_group_id || owner.parent_pid !== transport.pid ||
      owner.run_id !== session?.analysis_run?.run_id || lineage?.status !== 'verified' ||
      lineage.launcher_pid !== owner.pid || lineage.process_group_id !== owner.process_group_id ||
      lineage.launcher_parent_pid !== owner.parent_pid)
      throw new Error('unexpected probe ownership record');
    owned.push(owner);
  }
}
async function call(name, args, timeout = 360000) {
  const response = await client.callTool({ name, arguments: args }, { timeout, maxTotalTimeout: timeout });
  report.calls[name] = response;
  if (response.isError || !response.structuredContent || 'error' in response.structuredContent)
    throw new Error(`${name} failed; retained full error envelope`);
  return response.structuredContent.result;
}
function close() {
  return closePromise ??= closeOwned();
}
async function closeOwned() {
  try { collectOwned(); } catch (error) { report.ownership_error = String(error); }
  report.owned_runtime = owned;
  report.owned_pids_before_close = ownedProcesses();
  if (connected) {
    try { await call('close_binary', {}, 30000); }
    catch (error) { report.close_error = String(error); }
  }
  try { await client.close(); } catch (error) { report.client_close_error = String(error); }
  for (let attempt = 0; attempt < 50; attempt++) {
    if (ownedProcesses().length === 0 && readdirSync(config.tmp).length === 0) break;
    await new Promise(done => setTimeout(done, 100));
  }
  const remainingPids = ownedProcesses();
  const remainingPaths = readdirSync(config.tmp);
  const warnings = stderr.split('\n').filter(line => /cleanup.*(failed|incomplete)|shutdown was not confirmed/i.test(line));
  report.cleanup = { remaining_pids: remainingPids, remaining_paths: remainingPaths, warnings,
    verified: owned.length === 1 && report.owned_pids_before_close.length > 0 && remainingPids.length === 0 && remainingPaths.length === 0 && warnings.length === 0 &&
      !report.close_error && !report.client_close_error && !report.ownership_error };
  writeFileSync(config.stderr, stderr);
  report.passed = Boolean(report.analysis_passed && report.cleanup.verified && !report.error);
  writeFileSync(config.report, JSON.stringify(report, null, 2) + '\n');
  if (tmpDescriptor !== null) closeSync(tmpDescriptor);
}
let interrupted = false;
for (const signal of ['SIGINT', 'SIGTERM']) process.once(signal, () => {
  interrupted = true;
  report.error = `probe received ${signal}`;
  close().finally(() => process.exit(1));
});
try {
  if (createHash('sha256').update(readFileSync(fileURLToPath(import.meta.url))).digest('hex') !== config.probe_sha256)
    throw new Error('probe source changed after configuration');
  await client.connect(transport, { timeout: 30000 });
  connected = true;
  await client.listTools();
  const actualSha = createHash('sha256').update(readFileSync(config.binary)).digest('hex');
  if (actualSha !== config.fixture_sha256) throw new Error('fixture identity changed');
  const opened = await call('open_binary', { path: config.binary, provider_id: 'ghidra' }, 30000);
  if (opened.sha256 !== actualSha) throw new Error('REA opened a different artifact');
  const instruction = await call('inspect_native_instruction', { address: config.expected.address });
  const dossier = await call('analyze_function', { procedure: '0x401000' });
  session = await call('binary_session', {}, 30000);
  for (const tool of ['inspect_native_instruction', 'analyze_function']) {
    if (report.calls[tool].structuredContent.evidence?.subject?.digest?.sha256 !== actualSha)
      throw new Error('native evidence belongs to a different artifact');
  }
  report.analysis_passed = instruction.status === 'decoded' &&
    instruction.address === config.expected.address && instruction.bytes === config.expected.bytes &&
    String(instruction.mnemonic).toUpperCase() === config.expected.mnemonic && instruction.length === config.expected.length &&
    dossier.procedure?.address === '0x401000' && dossier.procedure?.body?.total_bytes === config.expected.body_bytes &&
    typeof dossier.pseudocode === 'string' && dossier.pseudocode.trim().length > 0;
  if (!report.analysis_passed) throw new Error('native instruction/function fixture assertions failed');
} catch (error) {
  report.error = String(error);
} finally {
  if (!interrupted) await close();
}
process.exitCode = report.passed ? 0 : 1;
