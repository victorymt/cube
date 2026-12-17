// Offline interaction check. Uses Chromium's own event loop with a fresh profile.
const fs = require('node:fs'), path = require('node:path'), os = require('node:os');
const {execFileSync} = require('node:child_process');
const panel = fs.readFileSync(path.resolve(__dirname,'../tools/devkit/debug_view.html'),'utf8');
function mock() {
  const ledger = [], captures = [], sample = document.createElement('canvas');
  const preview = location.search === '?preview', large = location.search === '?4k';
  sample.width = 1280; sample.height = 720;
  const g = sample.getContext('2d');
  const far = ['final','clay','shadow'], modes = [...far,'albedo','normal','ao','diffuse','specular'];
  const wait = n => new Promise(resolve => setTimeout(resolve,n));
  window.captures = captures;
  window.compares = [];
  window.recent = large ? {scene:'ring',compare:false,ok:false,shots:[],total_ms:1700} :
    location.search==='?first' ? null : {scene:'canyon',compare:true,ok:true,shots:[55,56],released_on_cpu:true,service_ms:115,total_ms:318};
  window.fetch = async (url,opt) => {
    if (url==='api/status') return Response.json({pid:12,alive:true,queued:0,busy:false,resolution:large ? '3840x2160' : '1280x720',startup_ms:750,
      startup_queue_ms:preview ? 1340 : undefined,
      startup_min_free_vram_mib:large ? 4096 : 0, startup_vram_free_mib:large ? 5120 : null,
      idle_png:preview || large || location.search==='?first',last_batch:window.recent,
      batch_stats:preview ? {completed:3,failed:1,shots:5} : undefined, shader_preview:preview,
      gpu:preview ? {mode:'preview', state:'waiting', running:1, waiting:2, reason:'可用内存不足', wait_ms:4880,
        legacy_busy:false, legacy_waiting:2, sample:{age_ms:300, gpu_busy_pct:62, vram_free_mib:3711,mem_available_mib:3121}} :
        large || location.search==='?first' ? {mode:'exclusive', running:0, waiting:1, sample:{vram_free_mib:2048}} : null,
      scenes:{ring:70,canyon:102,hall:80,cliff:76,forest:78}, modes, nearby:{ring:'hall',canyon:'cliff'},
      supported:{ring:far,canyon:far,hall:modes,cliff:modes,forest:modes},
      limits:{light:[0,2,1],fog:[0,2,0],exposure:[-1,1,0],fov:[5,120,70]},history:ledger});
    if (opt.method!=='POST' || opt.headers['Content-Type']!=='application/json') throw Error('unexpected request');
    if (url==='api/compare') {
      const settings = JSON.parse(opt.body), i = compares.push(settings);
      await wait(100);
      if (i===4) return Response.json({error:'队列已满'},{status:503});
      const base = {scene:settings.scene, mode:'final', fov:settings.fov, light:1, fog:0, exposure:0};
      if (preview) base.shader = 'builtin';
      const a = frame(100+i*2, base, '#ff0000');
      if (location.search==='?first') {
        await wait(2200); // Let status publish A before the initial pair completes.
        return Response.json({a,error:`已保留基准图 #${a.id}，B 采集失败`},{status:422});
      }
      if (i===2) return Response.json({a,error:'无法重载'},{status:422});
      const b = frame(a.id+1,settings,'#0000ff');
      Object.assign(b, {baseline_id:a.id,queue_ms:0,gpu_wait_ms:0,local_queue_ms:0});
      return Response.json({a,b,queue_ms:a.queue_ms,capture_ms:a.capture_ms+b.capture_ms});
    }
    if (url!=='api/capture') throw Error('unexpected request');
    const settings = JSON.parse(opt.body), id = captures.push(settings);
    if (id===3) await wait(700);
    if (id===5) return Response.json({error:'模拟队列已满'},{status:429});
    if (id===6) return Response.json({error:'重载失败，请检查 game.log'},{status:422});
    return Response.json(frame(id,settings,id===1 ? '#ff0000' : '#0000ff'));
  };
  function frame(id, settings, color) {
    g.fillStyle = color; g.fillRect(0,0,1280,720);
    g.fillStyle = '#00ff00'; g.fillRect(682,368,1,1);
    const record = {id, settings, queue_ms:71, local_queue_ms:2, gpu_wait_ms:69, capture_ms:200, image:sample.toDataURL(),report:`shots/${id}.txt`,fields:{
      'camera.position':settings.scene,'camera.target':'0,2,1','camera.fov_y_degrees':String(settings.fov),
      'capture.frame_id':id,'capture.simulation_tick':'36','render.coverage.far_patches':'1252',
      'render.coverage.live_pending':'0','render.coverage.far_pending':'0','render.coverage.target_missing_sections':'0'}};
    if (preview) record.shader = {active:settings.shader==='reload' ? 'preview' : 'builtin',revision:id>=7 ? 1 : 0};
    if (large) record.vram_free_mib = id===2 ? null : 3870;
    if (id!==2) Object.assign(record.fields, {
      'capture.prepare_ms':id===103 ? undefined : '84.000', 'capture.render_ms':id===103 ? '12' : '15',
      'capture.readback_ms':'2.863', 'capture.encode_ms':'94', 'capture.write_ms':'0.049'});
    else Object.assign(record.fields, {'capture.render_ms':'','capture.readback_ms':'nan','capture.write_ms':null});
    ledger.push(record);
    return record;
  }
}
async function check() {
  const $ = id => document.getElementById(id), click = id => $(id).click();
  const button = value => document.querySelector(`button[value="${value}"]`).click();
  const sleep = n => new Promise(resolve => setTimeout(resolve,n));
  const assert = (test,label) => { if (!test) throw Error(label); };
  const until = async (test,label) => { for(let i=0;i<100;i++){ if (test()) return; await sleep(20); } throw Error(label); };
  const sample = x => $('photo').getContext('2d').getImageData($('photo').width*x,$('photo').height/2,1,1).data;
  const timings = () => Array.from($('timings').tBodies[0].rows, row => Array.from(row.cells,cell=>cell.textContent).join('/'));
  try {
    await until(()=>!$('capture').disabled,'configuration');
    assert($('gpuTime').hidden && $('session').textContent.includes('进入世界 750 ms'),'startup before capture');
    const large = location.search==='?4k';
    if (location.search==='?preview') {
      assert(!$('lastBatch').hidden && $('lastShots').textContent.includes('裂谷湖对照　#55 / #56'),'batch IDs');
      assert($('handoff').textContent.includes('已交接') && $('lockTime').textContent==='持锁 115 ms　整批 318 ms','batch release');
    } else if (large) {
      assert($('lastShots').textContent.includes('失败　未出图') && $('lockTime').textContent==='持锁 —　整批 1.70 s','failed before lease');
      assert($('handoff').textContent==='交接 —','unknown handoff');
    } else assert($('lastBatch').hidden,'idle PNG disabled or no batch');
    if (large) assert(!$('vram').hidden && $('vram').textContent.includes('启动时空闲 5120 MiB'),'startup VRAM');
    else assert($('vram').hidden,'no VRAM warning outside 4K');
    if (location.search==='?first') {
      assert($('gpuSample').textContent==='空闲显存 2048 MiB','partial VRAM sample');
      button('clay'); click('compare');
      await sleep(1800);
      assert($('compare').disabled && $('right').disabled,'poll cannot select an unfinished pair');
      await until(()=>!$('error').hidden && sample(.3)[0]===255,'first pair partially failed');
      assert($('left').value==='' && $('right').value==='102' && $('divider').hidden,'only A available');
      assert($('error').textContent.includes('#102') && !$('draft').hidden,'baseline differs from draft');
      window.recent = {scene:'ring',compare:true,ok:false,shots:[102],released_on_cpu:false,service_ms:355,total_ms:901};
      await until(()=>!$('lastBatch').hidden,'poll partial failure');
      assert($('lastShots').textContent.includes('对照失败　#102') && $('handoff').textContent.includes('未提前交接'),'no early release');
      document.title = 'PANEL_OK';
      return;
    }
    click('capture');
    await until(()=> sample(.3)[0]===255,'first image');
    assert(!$('gpuTime').hidden && timings().join()==='B #1/2 ms/69 ms/84 ms/15 ms/2.863 ms/94 ms/0.049 ms/200 ms','single capture phases');
    if (location.search === '?preview') {
      assert($('session').textContent.includes('启动排队 1.34 s'),'startup wait');
      assert($('lastShots').textContent.includes('#55 / #56') && $('right').value==='1','latest batch independent of selected shots');
      assert(!$('batches').hidden && $('batches').textContent.includes('成功 3 批　失败 1 批　已出图 5 张'),'session batches');
      assert($('state').textContent.includes('等待 GPU'),'waiting state');
      assert(!$('gpu').hidden && $('gpuMode').textContent.includes('预览'),'queue open');
      assert($('gpuJobs').textContent.includes('运行 1') && $('gpuJobs').textContent.includes('等待 2'),'counts');
      assert($('gpuReason').textContent.includes('可用内存不足'),'reason');
      assert($('gpuTime').textContent.includes('69 ms'),'GPU wait');
      assert($('gpuSample').textContent.includes('62%') && $('gpuSample').textContent.includes('3711 MiB'),'cache');
    } else if (large) assert($('vram').textContent.includes('B 采集前空闲 3870 MiB'),'single VRAM sample');
    else assert($('gpu').hidden && $('batches').hidden && !$('session').textContent.includes('启动排队'),'queue opt-in');
    click('pin'); button('clay'); click('capture');
    await until(()=>sample(.3)[0]===255 && sample(.7)[2]===255,'split');
    assert($('note').textContent.includes('一致') && $('right').value==='2','pair');
    assert(timings()[0].startsWith('A #1/2 ms/69 ms/') && timings()[1]==='B #2/2 ms/69 ms/—/—/—/—/—/200 ms','independent shots with missing fields');
    if (large) assert($('vram').textContent.includes('A 采集前空闲 3870 MiB　B 采集前显存未确认，独占运行'),'unconfirmed VRAM');
    $('photo').dispatchEvent(new KeyboardEvent('keydown',{key:'ArrowRight'}));
    assert(sample(.51)[0]===255 && sample(.53)[2]===255,'keyboard split');
    $('zoom').children[1].click();
    const target = $('photo');
    const rect = target.getBoundingClientRect(), px = edge => Math.round(edge * devicePixelRatio);
    assert(target.width === px(rect.right) - px(rect.left) && target.height === px(rect.bottom) - px(rect.top),
      '1:1 canvas must match both snapped display edges');
    const pixels = target.getContext('2d').getImageData(Math.round(target.width/2)+41,Math.round(target.height/2)+8,3,1).data;
    assert(pixels[1]===0 && pixels[5]===255 && pixels[9]===0,'1:1 single-pixel detail');
    assert(document.documentElement.scrollWidth<=innerWidth,'page overflow');
    const mode = name => document.querySelector(`#modes button[value="${name}"]`);
    assert(mode('normal').disabled && !mode('shadow').disabled && $('modeNote').textContent.includes('巨环内廊'),'ring limits');
    button('normal');
    assert($('draft').hidden && captures.length===2,'disabled pass cannot change draft');
    button('hall'); button('normal');
    assert(!mode('normal').disabled && $('fov').value==='80','hall close-up');
    assert(!$('draft').hidden && !$('modeNote').hidden,'preview caveat');
    button('cliff');
    assert(mode('normal').getAttribute('aria-pressed')==='true' && $('fov').value==='76','preserve valid pass');
    button('specular');
    assert($('modeNote').textContent.includes('背光') && !mode('specular').disabled,'backlit material warning');
    button('canyon');
    assert(mode('normal').disabled && mode('final').getAttribute('aria-pressed')==='true','switch to final');
    assert($('modeNote').textContent.includes('已切至实景') && $('modeNote').textContent.includes('裂谷近壁'),'canyon limits');
    $('light').value='0.53'; $('light').dispatchEvent(new Event('input'));
    assert($('lightValue').value==='0.53×','light slider');
    click('reset'); button('canyon');
    assert($('fov').value==='102' && $('light').value==='1','scene lens and reset');
    click('capture'); click('auto'); button('forest'); button('ring'); button('forest');
    await until(()=>$('right').value==='4','queued request');
    assert(captures.length===4 && captures[3].scene==='forest' && captures[3].fov===78,'coalescing');
    assert($('note').textContent.includes('不同'),'different view');
    click('auto'); click('capture');
    await until(()=>!$('error').hidden,'failure');
    assert($('right').value==='4' && $('error').textContent.includes('队列已满'),'keep history after error');
    $('right').value='2'; $('right').dispatchEvent(new Event('change'));
    assert($('fov').value==='70' && $('reportB').href.endsWith('shots/2.txt'),'history');
    if (location.search === '?preview') {
      assert(!$('shaderPanel').hidden && captures[0].shader==='builtin','built-in preview default');
      $('shader').value='reload'; $('shader').dispatchEvent(new Event('change'));
      assert(!$('draft').hidden,'pending reload');
      click('capture');
      await until(()=>$('error').textContent.includes('game.log'),'shader error');
      assert($('right').value==='2' && captures[5].shader==='reload','preserve last shot');
      click('capture');
      await until(()=>$('title').textContent.includes('预览 1'),'reload after rejection');
      assert($('error').hidden && captures[6].shader==='reload','reload recovered');
      click('pin'); click('reset'); click('capture');
      await until(()=>$('right').value==='8','restore built-in');
      assert(captures[7].shader==='builtin' && $('title').textContent.includes('内建'),'builtin label');
      assert($('left').value==='7' && $('note').textContent.includes('一致'),'preview comparison');
      assert(document.documentElement.scrollWidth<=innerWidth,'shader panel overflow');
    } else assert($('shaderPanel').hidden && !('shader' in captures[0]),'no preview');
    const singles = captures.length;
    if (!$('shaderPanel').hidden) {
      $('shader').value='reload'; $('shader').dispatchEvent(new Event('change'));
    }
    button('forest'); button('normal');
    $('fov').value='89'; $('fov').dispatchEvent(new Event('input'));
    click('compare'); click('compare'); click('capture');
    assert($('compare').disabled && $('capture').disabled,'disable until pair completes');
    await until(()=>$('right').value==='103' && sample(.49)[0]===255 && sample(.51)[2]===255,'pair in one request');
    assert(compares.length===1 && captures.length===singles && compares[0].mode==='normal' && compares[0].fov===89,'pair payload');
    assert($('left').value==='102' && $('reportA').href.endsWith('/102.txt') && $('reportB').href.endsWith('/103.txt'),'pair links');
    assert($('note').textContent.includes('一致') && $('stats').textContent.includes('71 ms / 400 ms'),'pair totals');
    assert(!$('sharedWait').hidden && $('gpuTime').textContent.match(/69 ms/g)?.length===1,'one shared GPU wait');
    assert(timings()[0].startsWith('A #102/2 ms/69 ms/') && timings()[1].startsWith('B #103/—/—/—/12 ms/'),'separate pair timings');
    if (large) assert($('vram').textContent.includes('本组采集前空闲 3870 MiB') && !$('vram').textContent.includes('未确认'),'one shared VRAM sample');
    for (const row of $('timings').tBodies[0].rows) {
      const edge = cell => cell.getBoundingClientRect().right;
      if (innerWidth<500) assert(Math.abs(edge(row.cells[0])-edge(row.cells[1]))<1,'narrow timing labels align');
    }
    assert($('activity').scrollWidth<=$('activity').clientWidth,'timings fit');
    if (!$('shaderPanel').hidden) assert(compares[0].shader==='reload' && $('left').selectedOptions[0].text.includes('内建'),'builtin A');
    assert(document.documentElement.scrollWidth<=innerWidth,'compare overflow');
    click('compare');
    await until(()=>$('error').textContent.includes('无法重载'),'partial failure');
    assert($('left').value==='102' && $('right').value==='103' && $('right').querySelector('[value="104"]'),'partial A in history only');
    click('compare');
    $('right').value='2'; $('right').dispatchEvent(new Event('change'));
    await until(()=>!$('compare').disabled,'manual history during queue');
    assert($('right').value==='2' && $('left').value==='102' && $('left').querySelector('[value="107"]'),'manual selection retained');
    assert($('sharedWait').hidden && timings()[1].startsWith('B #2/2 ms/69 ms/'),'history restores original waits');
    click('compare');
    await until(()=>$('error').textContent.includes('队列已满'),'pair queue full');
    assert($('right').value==='2' && $('left').value==='102' && compares.length===4,'pair rejection kept selection');
    document.title = 'PANEL_OK';
  } catch (e) { document.title = 'PANEL_ERROR '+e.message; }
}
const dir = fs.mkdtempSync(path.join(os.tmpdir(),'view-panel-'));
try {
  const file = path.join(dir,'test.html');
  fs.writeFileSync(file,panel.replace('<script>',`<script>(${mock})();</script><script>`).replace('</html>',`<script>(${check})();</script></html>`));
  for (const [size,dpr,query='?preview'] of [['1366,900',1,''],['1440,990',1],['390,850',1],['1280,820',1.25],['1024,768',1,'?first'],['480,900',1,'?4k']]) {
    const html = execFileSync(process.env.CHROMIUM || 'chromium',['--headless','--disable-gpu','--disable-background-networking','--host-resolver-rules=MAP * ~NOTFOUND',
      '--disable-extensions','--no-first-run',`--force-device-scale-factor=${dpr}`,`--user-data-dir=${dir}/profile`,`--window-size=${size}`,
      '--virtual-time-budget=11000','--dump-dom','file://'+file+query],{encoding:'utf8',timeout:30000});
    const result = html.match(/<title>([^<]*)<\/title>/)?.[1];
    if (result!=='PANEL_OK') throw Error(`${size} ${result}`);
    console.log(`Debug View panel passed ${size} @ ${dpr}`);
  }
} finally { fs.rmSync(dir,{recursive:true,force:true}); }
