// Offline interaction check. Uses Chromium's own event loop with a fresh profile.
const fs = require('node:fs'), path = require('node:path'), os = require('node:os');
const {execFileSync} = require('node:child_process');
const panel = fs.readFileSync(path.resolve(__dirname,'../tools/devkit/debug_view.html'),'utf8');
function mock() {
  const ledger = [], captures = [], sample = document.createElement('canvas');
  const preview = location.search === '?preview';
  sample.width = 1280; sample.height = 720;
  const g = sample.getContext('2d');
  const far = ['final','clay','shadow'], modes = [...far,'albedo','normal','ao','diffuse','specular'];
  const wait = n => new Promise(resolve => setTimeout(resolve,n));
  window.captures = captures;
  window.fetch = async (url,opt) => {
    if (url==='api/status') return Response.json({pid:12,alive:true,queued:0,busy:false,resolution:'1280x720',startup_ms:750,
      shader_preview:preview,
      gpu:preview ? {mode:'preview', state:'waiting', running:1, waiting:2, reason:'可用内存不足', wait_ms:4880,
        legacy_busy:false, legacy_waiting:2, sample:{age_ms:300, gpu_busy_pct:62, vram_free_mib:3711,mem_available_mib:3121}} : null,
      scenes:{ring:70,canyon:102,hall:80,cliff:76,forest:78}, modes, nearby:{ring:'hall',canyon:'cliff'},
      supported:{ring:far,canyon:far,hall:modes,cliff:modes,forest:modes},
      limits:{light:[0,2,1],fog:[0,2,0],exposure:[-1,1,0],fov:[5,120,70]},history:ledger});
    if (url!=='api/capture' || opt.method!=='POST' || opt.headers['Content-Type']!=='application/json') throw Error('unexpected request');
    const settings = JSON.parse(opt.body), id = captures.push(settings);
    if (id===3) await wait(700);
    if (id===5) return Response.json({error:'模拟队列已满'},{status:429});
    if (id===6) return Response.json({error:'重载失败，请检查 game.log'},{status:422});
    g.fillStyle = id===1 ? '#ff0000' : '#0000ff'; g.fillRect(0,0,1280,720);
    g.fillStyle = '#00ff00'; g.fillRect(682,368,1,1);
    const record = {id, settings, queue_ms:71, local_queue_ms:2, gpu_wait_ms:69, capture_ms:200, image:sample.toDataURL(),report:`shots/${id}.txt`,fields:{
      'camera.position':settings.scene,'camera.target':'0,2,1','camera.fov_y_degrees':String(settings.fov),
      'capture.frame_id':id,'capture.simulation_tick':'36','render.coverage.far_patches':'1252',
      'render.coverage.live_pending':'0','render.coverage.far_pending':'0','render.coverage.target_missing_sections':'0'}};
    if (preview) record.shader = {active:settings.shader==='reload' ? 'preview' : 'builtin',revision:id>=7 ? 1 : 0};
    ledger.push(record);
    return Response.json(record);
  };
}
async function check() {
  const $ = id => document.getElementById(id), click = id => $(id).click();
  const button = value => document.querySelector(`button[value="${value}"]`).click();
  const sleep = n => new Promise(resolve => setTimeout(resolve,n));
  const assert = (test,label) => { if (!test) throw Error(label); };
  const until = async (test,label) => { for(let i=0;i<100;i++){ if (test()) return; await sleep(20); } throw Error(label); };
  const sample = x => $('photo').getContext('2d').getImageData($('photo').width*x,$('photo').height/2,1,1).data;
  try {
    await until(()=>!$('capture').disabled,'configuration');
    click('capture');
    await until(()=> sample(.3)[0]===255,'first image');
    if (location.search === '?preview') {
      assert($('state').textContent.includes('等待 GPU'),'waiting state');
      assert(!$('gpu').hidden && $('gpuMode').textContent.includes('预览'),'queue open');
      assert($('gpuJobs').textContent.includes('运行 1') && $('gpuJobs').textContent.includes('等待 2'),'counts');
      assert($('gpuReason').textContent.includes('可用内存不足'),'reason');
      assert($('gpuTime').textContent.includes('69 ms'),'GPU wait');
      assert($('gpuSample').textContent.includes('62%') && $('gpuSample').textContent.includes('3711 MiB'),'cache');
    } else assert($('gpu').hidden,'queue opt-in');
    click('pin'); button('clay'); click('capture');
    await until(()=>sample(.3)[0]===255 && sample(.7)[2]===255,'split');
    assert($('note').textContent.includes('一致') && $('right').value==='2','pair');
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
    document.title = 'PANEL_OK';
  } catch (e) { document.title = 'PANEL_ERROR '+e.message; }
}
const dir = fs.mkdtempSync(path.join(os.tmpdir(),'view-panel-'));
try {
  const file = path.join(dir,'test.html');
  fs.writeFileSync(file,panel.replace('<script>',`<script>(${mock})();</script><script>`).replace('</html>',`<script>(${check})();</script></html>`));
  for (const [size,dpr] of [['1366,900',1],['1440,990',1],['390,850',1],['1280,820',1.25]]) {
    const html = execFileSync(process.env.CHROMIUM || 'chromium',['--headless','--disable-gpu','--disable-background-networking','--host-resolver-rules=MAP * ~NOTFOUND',
      '--disable-extensions','--no-first-run',`--force-device-scale-factor=${dpr}`,`--user-data-dir=${dir}/profile`,`--window-size=${size}`,
      '--virtual-time-budget=11000','--dump-dom','file://'+file+(size==='1366,900'?'':'?preview')],{encoding:'utf8',timeout:30000});
    const result = html.match(/<title>([^<]*)<\/title>/)?.[1];
    if (result!=='PANEL_OK') throw Error(`${size} ${result}`);
    console.log(`Debug View panel passed ${size} @ ${dpr}`);
  }
} finally { fs.rmSync(dir,{recursive:true,force:true}); }
