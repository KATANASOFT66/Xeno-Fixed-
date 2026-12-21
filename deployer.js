#!/usr/bin/env node
'use strict';

// Deploys the source tree to https://github.com/KATANASOFT66/Xeno-Fixed-
// Usage:
//   node deployer.js                 (asks for a token)
//   GITHUB_TOKEN=... node deployer.js
//   node deployer.js --dry-run       (lists what would be uploaded)
//
// Only source/config files are uploaded. Build output, binaries, logs and
// local package caches are ignored.

const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const readline = require('readline');
const { Writable } = require('stream');

const OWNER = 'KATANASOFT66';
const REPO = 'Xeno-Fixed-';
const BRANCH = 'main';
const COMMIT_MESSAGE = process.env.COMMIT_MESSAGE || 'Update source';

const ROOT = __dirname;

// Directories that are never deployed.
const IGNORED_DIRS = new Set([
  '.git', '.vs', '.vscode', 'build', 'obj', 'bin', 'node_modules',
  'vcpkg_installed', 'Backup', '__pycache__', 'MiscTest', 'XenoTestUI',
]);

// Extensions that are deployed (everything else is skipped).
const INCLUDED_EXTENSIONS = new Set([
  '.lua', '.cpp', '.c', '.h', '.hpp', '.cs', '.xaml', '.rc', '.in',
  '.json', '.md', '.txt', '.py', '.js', '.bat', '.command', '.htm',
  '.vcxproj', '.filters', '.sln', '.csproj', '.settings', '.gitignore',
  '.gitattributes', '.testing', '.base64',
]);

// Individual files that are skipped even if the extension matches.
const IGNORED_FILES = new Set(['.DS_Store', 'Thumbs.db']);

const args = new Set(process.argv.slice(2));
const DRY_RUN = args.has('--dry-run');
const PRUNE = args.has('--prune');
const TOKEN_ARG = process.argv.find((a) => a.startsWith('--token='));

function walk(dir, base, out) {
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    const full = path.join(dir, entry.name);
    const rel = base ? base + '/' + entry.name : entry.name;
    if (entry.isDirectory()) {
      if (IGNORED_DIRS.has(entry.name)) continue;
      walk(full, rel, out);
    } else if (entry.isFile()) {
      if (IGNORED_FILES.has(entry.name)) continue;
      const ext = path.extname(entry.name).toLowerCase();
      if (!INCLUDED_EXTENSIONS.has(ext)) continue;
      out.push({ full, rel });
    }
  }
}

function gitBlobSha(buffer) {
  return crypto
    .createHash('sha1')
    .update(`blob ${buffer.length}\0`)
    .update(buffer)
    .digest('hex');
}

function promptHidden(question) {
  return new Promise((resolve, reject) => {
    if (!process.stdin.isTTY) {
      process.stderr.write(question);
      const rl = readline.createInterface({ input: process.stdin });
      rl.once('line', (line) => {
        rl.close();
        resolve(line.trim());
      });
      return;
    }
    process.stdout.write(question);
    let muted = false;
    const output = new Writable({
      write(chunk, encoding, callback) {
        if (!muted) process.stdout.write(chunk, encoding);
        callback();
      },
    });
    const rl = readline.createInterface({ input: process.stdin, output, terminal: true });
    muted = true;
    rl.once('line', (line) => {
      muted = false;
      process.stdout.write('\n');
      rl.close();
      resolve(line.trim());
    });
    rl.once('SIGINT', () => {
      rl.close();
      reject(new Error('cancelled'));
    });
  });
}

async function getToken() {
  if (process.env.GITHUB_TOKEN) return process.env.GITHUB_TOKEN.trim();
  if (process.env.GH_TOKEN) return process.env.GH_TOKEN.trim();
  if (TOKEN_ARG) return TOKEN_ARG.slice('--token='.length).trim();
  const token = await promptHidden('GitHub token: ');
  if (!token) throw new Error('no token provided');
  return token;
}

function makeClient(token) {
  return async function api(method, endpoint, body) {
    const response = await fetch(`https://api.github.com${endpoint}`, {
      method,
      headers: {
        Authorization: `Bearer ${token}`,
        Accept: 'application/vnd.github+json',
        'X-GitHub-Api-Version': '2022-11-28',
        'User-Agent': 'Xeno-Fixed-deployer',
        ...(body ? { 'Content-Type': 'application/json' } : {}),
      },
      body: body ? JSON.stringify(body) : undefined,
    });
    const text = await response.text();
    let data = null;
    if (text) {
      try {
        data = JSON.parse(text);
      } catch {
        data = text;
      }
    }
    if (!response.ok) {
      const message = data && data.message ? data.message : String(data || response.statusText);
      const error = new Error(`${method} ${endpoint} failed (${response.status}): ${message}`);
      error.status = response.status;
      throw error;
    }
    return data;
  };
}

async function mapLimit(items, limit, worker) {
  const results = new Array(items.length);
  let next = 0;
  async function run() {
    while (true) {
      const index = next++;
      if (index >= items.length) return;
      results[index] = await worker(items[index], index);
    }
  }
  await Promise.all(Array.from({ length: Math.min(limit, items.length) }, run));
  return results;
}

async function main() {
  const files = [];
  walk(ROOT, '', files);

  const entries = files.map(({ full, rel }) => {
    const buffer = fs.readFileSync(full);
    return { path: rel, buffer, sha: gitBlobSha(buffer), size: buffer.length };
  });

  const totalBytes = entries.reduce((sum, e) => sum + e.size, 0);
  console.log(`${entries.length} source files (${(totalBytes / 1024 / 1024).toFixed(2)} MiB)`);

  if (DRY_RUN) {
    for (const entry of entries) console.log(`  ${entry.path}`);
    return;
  }

  const token = await getToken();
  const api = makeClient(token);

  console.log(`Target: ${OWNER}/${REPO} (${BRANCH})`);

  let parentCommit = null;
  let baseTree = null;
  try {
    const ref = await api('GET', `/repos/${OWNER}/${REPO}/git/ref/heads/${BRANCH}`);
    parentCommit = ref.object.sha;
    const commit = await api('GET', `/repos/${OWNER}/${REPO}/git/commits/${parentCommit}`);
    baseTree = commit.tree.sha;
  } catch (error) {
    if (error.status !== 404 && error.status !== 409) throw error;
    console.log('Branch is empty or missing; creating the first commit.');
  }

  // Existing blobs (path -> sha) so unchanged files are not re-uploaded.
  const remote = new Map();
  if (baseTree) {
    const tree = await api('GET', `/repos/${OWNER}/${REPO}/git/trees/${baseTree}?recursive=1`);
    for (const item of tree.tree || []) {
      if (item.type === 'blob') remote.set(item.path, item.sha);
    }
  }

  const changed = entries.filter((e) => remote.get(e.path) !== e.sha);
  const unchanged = entries.length - changed.length;
  console.log(`${changed.length} changed, ${unchanged} unchanged`);

  const deletions = [];
  if (PRUNE && baseTree) {
    const local = new Set(entries.map((e) => e.path));
    for (const remotePath of remote.keys()) {
      if (!local.has(remotePath)) deletions.push(remotePath);
    }
    if (deletions.length) console.log(`${deletions.length} remote files will be deleted`);
  }

  if (changed.length === 0 && deletions.length === 0) {
    console.log('Nothing to deploy.');
    return;
  }

  const blobs = await mapLimit(changed, 8, async (entry) => {
    const blob = await api('POST', `/repos/${OWNER}/${REPO}/git/blobs`, {
      content: entry.buffer.toString('base64'),
      encoding: 'base64',
    });
    process.stderr.write('.');
    return { path: entry.path, mode: '100644', type: 'blob', sha: blob.sha };
  });
  if (changed.length) process.stderr.write('\n');

  const treeItems = blobs.slice();
  for (const remotePath of deletions) {
    treeItems.push({ path: remotePath, mode: '100644', type: 'blob', sha: null });
  }

  const tree = await api('POST', `/repos/${OWNER}/${REPO}/git/trees`, {
    ...(baseTree ? { base_tree: baseTree } : {}),
    tree: treeItems,
  });

  const commit = await api('POST', `/repos/${OWNER}/${REPO}/git/commits`, {
    message: COMMIT_MESSAGE,
    tree: tree.sha,
    ...(parentCommit ? { parents: [parentCommit] } : {}),
  });

  if (parentCommit) {
    await api('PATCH', `/repos/${OWNER}/${REPO}/git/refs/heads/${BRANCH}`, {
      sha: commit.sha,
      force: false,
    });
  } else {
    await api('POST', `/repos/${OWNER}/${REPO}/git/refs`, {
      ref: `refs/heads/${BRANCH}`,
      sha: commit.sha,
    });
  }

  console.log(`Deployed ${changed.length} file(s) in commit ${commit.sha}`);
  console.log(`https://github.com/${OWNER}/${REPO}/commit/${commit.sha}`);
}

main().catch((error) => {
  console.error(`\nDeploy failed: ${error.message}`);
  process.exit(1);
});
