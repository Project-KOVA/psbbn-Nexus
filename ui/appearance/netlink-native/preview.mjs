/* Local PCSX2 preview of the combined NetLink Worker. No cloud credentials. */
import { spawn } from 'node:child_process';
import { constants, copyFileSync, existsSync } from 'node:fs';
import http from 'node:http';
import { networkInterfaces } from 'node:os';
import { resolve, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { DatabaseSync } from 'node:sqlite';
import worker from '../../../services/ps2-netlink/src/providers-worker.ts';
import { refreshDue } from '../../../services/ps2-netlink/src/refresh.ts';

const root=fileURLToPath(new URL('../../../',import.meta.url));
const output=join(root,'build/netlink-native-v09');
const emu=join(output,'emulator');
const elf=join(output,'NetLink.elf');
const disc=process.argv[2] && resolve(process.argv[2]);
if (disc && !existsSync(disc)) throw Error('The specified game image is missing.');
const host=Object.values(networkInterfaces()).flat().find(n=>n?.family==='IPv4' && !n.internal)?.address;
const path='/v1/servers?provider=sandstorm&disc_id=SLUS_207.44&format=ps2';

function previewDatabase() {
  const cache=join(output,'preview.sqlite');
  try { copyFileSync(join(root,'build/netlink-native-v06/snapshot.sqlite'),cache,constants.COPYFILE_EXCL); }
  catch (error) { if (error.code!=='EEXIST') throw error; }
  const sqlite=new DatabaseSync(cache);
  return { prepare(sql) {
    const stmt=sqlite.prepare(sql);
    return { all:()=>({results:stmt.all()}),bind:(...args)=>({
      first:()=>stmt.get(...args)??null,run:()=>stmt.run(...args)
    }) };
  },batch(writes) {
    sqlite.exec('BEGIN');
    try { for (const w of writes) w.run(); sqlite.exec('COMMIT'); }
    catch (error) { sqlite.exec('ROLLBACK'); throw error; }
  }};
}

let api,timer,online=false;
if (host) {
  try {
    const db=previewDatabase();
    api=http.createServer(async (req,res)=>{
      if (req.socket.remoteAddress!==host || req.method!=='GET' || req.url!==path) {
        res.writeHead(404).end(); return;
      }
      try {
        const response=await worker.fetch(new Request('http://netlink.local'+path),{DB:db});
        const body=await response.text();
        res.writeHead(response.status,{'Content-Length':Buffer.byteLength(body),'Connection':'close',
          'Content-Type':'text/plain','Cache-Control':'no-store'}).end(body);
      } catch { res.writeHead(503).end(); }
    });
    await new Promise((ok,fail)=>api.once('error',fail).listen(8787,host,ok));
    online=true;
    const collect=()=>refreshDue(db,['sandstorm']).catch(error=>console.error(error.message));
    void collect();
    timer=setInterval(collect,60000);
  } catch (error) { console.error('Starting with saved counts.',error.message); }
}
const args=['-portable','-nofullscreen'];
if (online) args.push('-gameargs','netlink='+host);
args.push(...(disc ? ['-elf',elf,disc] : [elf]));
try {
  const child=spawn(join(emu,'pcsx2-qt.exe'),args,{cwd:emu,stdio:'inherit',
    env:{...process.env,QT_QPA_PLATFORM:'windows',QT_PLUGIN_PATH:join(emu,'QtPlugins'),
      QT_QPA_PLATFORM_PLUGIN_PATH:join(emu,'QtPlugins/platforms')}});
  process.exitCode=await new Promise((ok,fail)=>child.once('error',fail).once('exit',code=>ok(code??1)));
} finally { clearInterval(timer); if (api?.listening) api.close(); }
