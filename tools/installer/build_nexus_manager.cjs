// Build the reusable Nexus Manager on the pinned integrated Orbit distribution.
const assert = require('node:assert/strict');
const crypto = require('node:crypto');
const fs = require('node:fs');
const path = require('node:path');
const root = path.resolve(__dirname, '../..');
const asar = require(path.join(root, 'build/orbit-nexus-source-export/node_modules/@electron/asar'));
const refreshMovies = process.argv.includes('--refresh-movies');
const mainPreview = process.argv.includes('--main-preview');
const stable = !refreshMovies && !mainPreview && !process.argv.includes('--sony-mp4');
const out = path.join(root, stable ? 'build/nexus-manager' : mainPreview ? 'build/main-preview-v22/manager' :
  refreshMovies ? 'build/sony-movie-refresh-v01' : 'build/sony-movie-manager-v01');
const base = path.join(root, 'build/orbit-nexus-manager-third-party-v21');
const hash = file => crypto.createHash('sha256').update(fs.readFileSync(file)).digest('hex');

async function main() {
  const receipt = JSON.parse(fs.readFileSync(path.join(base, 'preview-receipt.json')));
  const archive = 'resources/app.asar';
  const source = path.join(base, 'win-unpacked');
  assert.equal(hash(path.join(source, archive)), receipt.app_asar_sha256);
  if (fs.existsSync(path.join(out,'win-unpacked'))) throw new Error('Manager output already exists: '+out);
  fs.mkdirSync(out, {recursive:true});
  const temp = fs.mkdtempSync(path.join(out, 'orbit-'));
  const app = path.join(temp, 'win-unpacked');
  try {
    fs.cpSync(source, app, {recursive:true});
    const sourceTree = path.join(temp, 'asar');
    asar.extractAll(path.join(source, archive), sourceTree);
    const member = path.join('dist','src','nexus','nexus-package.cjs');
    fs.copyFileSync(path.join(root, 'installer/orbit/nexus-package.cjs'), path.join(sourceTree, member));
    fs.copyFileSync(path.join(root,'installer/orbit/nexus-jobs.cjs'),
      path.join(sourceTree,'dist/src/nexus/nexus-jobs.cjs'));
    await asar.createPackage(sourceTree, path.join(app, archive));
    assert.ok(asar.extractFile(path.join(app, archive), member).equals(fs.readFileSync(path.join(sourceTree,member))));
    const helpers = ['Ext2Update.cs','NexusUpdateWriter.cs','Prepare-Nexus-Update.ps1','Install-Nexus-Spare.ps1',
      'Nexus-PackageRequirements.ps1','Test-NexusRelease.ps1','nexus-release-public.xml'];
    for (const name of helpers) {
      fs.copyFileSync(path.join(root, 'tools/installer',name), path.join(app,'resources/nexus-installer',name));
    }
    fs.cpSync(app, path.join(out,'win-unpacked'), {recursive:true,force:false,errorOnExist:true});
    fs.writeFileSync(path.join(out,stable ? 'Open Nexus Manager.cmd' : mainPreview ? 'Open Nexus Hardware Preview Manager.cmd' :
      refreshMovies ? 'Open Orbit Refresh Movies.cmd' : 'Open Orbit Sony MP4 Test.cmd'),
      '@echo off\r\nstart "" /D "%~dp0win-unpacked" "%~dp0win-unpacked\\OrbitPS2 Manager - LUNA Edition.exe"\r\n');
  } finally {
    fs.rmSync(temp, {recursive:true,force:true});
  }
}
main().catch(error => { console.error(error); process.exitCode=1; });
