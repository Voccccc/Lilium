// SPDX-License-Identifier: GPL-3.0-only
// Node 24, run from the project root with a pinned alpha or Beta 1 portable ZIP.
const {DatabaseSync}=require('node:sqlite');
const assert=require('node:assert/strict');
const fs=require('node:fs'), path=require('node:path');
const {execFileSync}=require('node:child_process');
const zip=process.argv[2] || 'out/alpha5/Lilium-win64.zip';
const digest=require('node:crypto').createHash('sha256').update(fs.readFileSync(zip)).digest('hex');
const version=new Map([
  ['4e8d5ed4b45160026ebb9757a3497717235cd14d761fb2db0ac7395bf73c721f',5],
  ['6066638a184c9a38b44e9827fa51e127a06de8405439884b855ec999e2df0bbb',6],
  ['64712d709790dafe80e2404663ab998d80d7ed2c6b2e1a98b14733e365b95eda','Beta 1'],
  ['5a8e1c0d5f7a989c1f2e7a305fdb4447c6637d9e5299e4ac0ed22232cf32c9ba','Beta 1 refresh']
]).get(digest);
assert.ok(version,'Unrecognized upgrade archive');
const root=fs.mkdtempSync(path.resolve('build/upgrade-'));
const old=path.join(root,'original'), copy=path.join(root,'copy');
fs.mkdirSync(old);
execFileSync('tar.exe',['-xf',zip,'-C',root]);
function launch(dir,exe){
  execFileSync(exe,['--idle-check'],{cwd:dir,windowsHide:true,timeout:20000});
  console.log(fs.readFileSync(path.join(dir,'idle.txt'),'utf8').trim());
}
const alpha=path.join(root,'Lilium/Lilium.exe');
const profile=dir=>path.join(dir,'idle-profile');
function open(dir){
  const db=new DatabaseSync(path.join(profile(dir),'state.db'));
  db.prepare('ATTACH ? AS music').run(path.join(profile(dir),'music.db'));
  return db;
}
launch(old,alpha);
const seed=open(old);
seed.exec(`BEGIN;
  UPDATE options SET v='37' WHERE k='volume';
  UPDATE options SET v='1' WHERE k IN ('graphic','vector','track','pure');
  UPDATE options SET v='-5' WHERE k='band2';
  UPDATE options SET v='1234' WHERE k='position';
  INSERT INTO music.songs VALUES ('A.flac','Lied','Clara','Opus',90000,0);
  INSERT INTO queue VALUES ('A.flac','Lied','Clara','Opus',90000,0,0),
   ('B.flac','Été','李','Suite',40000,3000,1),('A.flac','Lied','Clara','Opus',90000,0,0);
  INSERT INTO excluded VALUES('C.wav',1);
  INSERT INTO smart VALUES('Favorites','Opus');
  INSERT INTO edits VALUES('A.flac','Lied','Clara','Opus');
  COMMIT;`);
seed.close();
launch(old,alpha);
function snapshot(dir){
  const db=open(dir), rows=q=>db.prepare(q).all();
  for(const schema of ['main','music'])assert.equal(rows('PRAGMA '+schema+'.integrity_check')[0].integrity_check,'ok');
  const tables=['queue','smart','edits','excluded','music.songs','music.roots','covers'];
  const state=Object.fromEntries(tables.map(t=>[t,rows('SELECT * FROM '+t+' ORDER BY rowid')]));
  // Alpha 5 stored these integers as decimal strings.
  for(const item of state.queue) for(const key of ['duration','offset','segment'])
    item[key]=String(item[key]);
  state.options=Object.fromEntries(rows('SELECT * FROM options').map(o=>[o.k,String(o.v)]));
  db.close();
  return state;
}
const baseline=snapshot(old);
assert.equal(baseline.options.volume,'37');
assert.equal(baseline.options.position,'1234');
assert.equal(baseline.options.band2,'-5');
assert.equal(baseline.queue.length,3);
assert.equal(baseline.options.space,typeof version==='number'?undefined:'0');
baseline.options.space='0';
baseline.options.restartFirst='1';
fs.cpSync(old,copy,{recursive:true});
for(let pass=0;pass<2;pass++){
  launch(copy,path.resolve('build/Lilium.exe'));
  assert.deepEqual(snapshot(copy),baseline);
}
console.log((typeof version==='number'?'Alpha ':'')+version+' upgrade and reopen passed');
