<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#0a1118">
<meta name="description" content="《Voxelcraft》母星实机影像集。从林间空地到远古巨环，再飞向轨道。">
<title>母星纪行 · Voxelcraft</title>
<link rel="icon" href="data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 64 64'%3E%3Crect width='64' height='64' fill='%23091119' rx='14'/%3E%3Cg fill='none' stroke='%23ffcf80' stroke-width='3'%3E%3Ccircle cx='32' cy='32' r='19'/%3E%3Cellipse cx='32' cy='32' rx='31' ry='8' transform='rotate(-28 32 32)'/%3E%3C/g%3E%3C/svg%3E">
<style>
:root{color-scheme:dark;--ink:#f8f7ef;--gold:#ffd18a;--cream:#ffdc9f;--base:#080f16;--sub:#c7d0d6;--edge:clamp(28px,5.4vw,148px);--line:rgba(253,251,237,.29);--serif:'Noto Serif CJK SC','Songti SC','Source Han Serif SC','STSong',serif;--mono:'JetBrains Mono','SFMono-Regular','Consolas',monospace;--sans:'Inter','Noto Sans CJK SC','Microsoft Yahei','PingFang SC',sans-serif;--navh:clamp(91px,min(9.35vw,15.8svh),192px);--button:clamp(44px,5.9svh,58px)}
*{box-sizing:border-box}html,body{margin:0;background:var(--base);color:var(--ink);font-family:var(--sans);-webkit-font-smoothing:antialiased}body{overscroll-behavior:none}button{font:inherit;color:inherit;appearance:none;background:none;border:0;padding:0;cursor:pointer;display:inline-flex;align-items:center;justify-content:center;gap:10px;white-space:nowrap;letter-spacing:.055em;-webkit-tap-highlight-color:transparent;transition:background .2s,color .2s,border-color .2s,transform .2s}button:disabled{cursor:default;opacity:.55}button:focus-visible,video:focus-visible{outline:3px solid var(--gold);outline-offset:4px}button:active{transform:scale(.975)}img,svg{display:block;user-select:none;-webkit-user-drag:none}svg{width:21px;height:21px;stroke:currentColor;stroke-width:1.7;stroke-linecap:round;stroke-linejoin:round;fill:none;flex-shrink:0}.defs{position:absolute;width:0;height:0;overflow:hidden}.mono{font-family:var(--mono);font-variant-numeric:tabular-nums}.sr{position:absolute;width:1px;height:1px;clip-path:inset(50%);overflow:hidden}[hidden]{display:none!important}h1,h2,p,figure{margin:0}::selection{color:#101821;background:#ffdb9c}
#exhibit{min-height:100vh;min-height:100svh;display:flex;flex-direction:column;justify-content:space-between;isolation:isolate;overflow:hidden;position:relative;padding:clamp(22px,4.3svh,62px) var(--edge) clamp(24px,4.8svh,65px)}
#landscape,.plate,#veil{position:absolute;inset:0;width:100%;height:100%}#landscape{z-index:-3;overflow:hidden;background:#101f2b}.plate{object-fit:cover;opacity:0;transition:opacity .6s ease-in-out}.plate.current{opacity:1}#veil{z-index:-2;background:linear-gradient(180deg,rgba(6,15,26,.44) 0%,rgba(6,15,26,0) 22%,transparent 34%,rgba(7,14,22,.33) 60%,rgba(6,13,20,.83) 83%,#060d14 106%),linear-gradient(90deg,rgba(5,14,23,.58) 0%,rgba(5,14,23,.32) 25%,rgba(5,14,23,.02) 60%,rgba(4,10,17,.05) 100%)}
header,.tools,.brand,.wordmark,.hero,.buttons,.rank,.facts,.eyebrow,.viewerTop,.viewerFoot,.panels,.caption,.tally,.viewActions{display:flex;align-items:center}header,.hero,.viewerTop,.viewerFoot{justify-content:space-between}.brand{gap:14px}.brandMark{width:56px;height:49px;stroke-width:1.8}.wordmark{gap:17px}.wordmark b{font:700 clamp(20px,1.55vw,32px)/1 var(--serif);letter-spacing:.15em}.wordmark span{letter-spacing:.21em;font-family:Arial,sans-serif;font-size:clamp(10px,.79vw,15px);font-weight:600;line-height:1.45;opacity:.88;border-left:1px solid rgba(255,255,255,.41);padding-left:18px}.tools{gap:25px;font-size:clamp(14px,.96vw,20px);font-weight:500}.tools>i{height:19px;width:1px;background:var(--line)}.tool{min-height:42px;text-shadow:0 1px 10px #13212b52}.tool svg{width:22px;height:22px}.fs{min-width:34px}.fs svg{width:23px;height:23px}.fs .shrink,:fullscreen .fs .expand{display:none}:fullscreen .fs .shrink{display:block}
#deck{margin-top:clamp(90px,13svh,220px)}.hero{align-items:flex-end;gap:30px;margin-bottom:clamp(32px,6.5svh,95px)}.intro{position:relative;max-width:clamp(410px,35vw,670px);text-shadow:0 2px 22px rgba(0,6,10,.22)}.eyebrow{gap:15px;color:var(--gold);font:500 clamp(12px,.94vw,18px)/1.3 var(--mono);letter-spacing:.135em}.eyebrow:before{content:'';height:2px;width:36px;background:var(--gold)}.eyebrow span{font:600 .94em/1.5 Arial,sans-serif;letter-spacing:.24em}h1{font-family:var(--serif);font-size:clamp(60px,min(6.6vw,11svh),142px);font-weight:700;letter-spacing:.07em;margin:clamp(9px,1.4svh,23px) 0 clamp(15px,2.15svh,34px) -.04em;line-height:1.22;text-wrap:nowrap}.intro p{font-size:clamp(15px,1.09vw,22px);font-weight:400;letter-spacing:.055em;color:#f1f3f2;line-height:1.9;text-wrap:pretty;max-width:26.8em;text-shadow:0 1px 8px #02091066}.buttons{gap:15px;margin-top:clamp(24px,3.65svh,61px)}.cta{min-height:var(--button);padding:0 clamp(19px,1.63vw,34px);border-radius:4px;letter-spacing:.075em;font-weight:600;font-size:clamp(14px,1vw,18px);gap:11px}.cta .mono{font-size:.86em;font-weight:500;letter-spacing:.01em;opacity:.75;margin-left:3px}.primary{background:var(--gold);color:#1e1b14}.primary svg{width:17px;height:17px}.secondary{background:#0d192164;border:1px solid #fcfcee80;backdrop-filter:blur(9px)}.secondary svg{width:19px;height:19px}
.facts{align-items:flex-end;flex-direction:column;gap:clamp(24px,3.7svh,61px);flex-shrink:0}.reading{position:relative;padding-right:20px;text-align:right;text-shadow:0 2px 14px #0008}.reading:after{content:'';position:absolute;right:0;top:6px;bottom:4px;width:6px;background:repeating-linear-gradient(to top,#fff9 0 1px,transparent 1px 8px);border-right:1px solid #fff5}.reading:before{content:'';position:absolute;right:-2px;top:4px;background:var(--gold);width:13px;height:2px}.reading small{display:block;color:#f5f4ee;font-size:clamp(12px,.9vw,18px);letter-spacing:.16em;margin:0 -.16em 5px 0}.reading strong{font:400 clamp(30px,2.9vw,64px)/1.1 var(--mono);letter-spacing:-.05em}.reading em{font:400 clamp(15px,1.17vw,25px)/1.3 var(--mono);margin-left:.45em;color:var(--gold)}.rank{gap:12px}.tally{gap:12px;font-size:clamp(13px,1vw,20px);margin-right:12px}.tally b{font-weight:500}.tally i{width:24px;height:1px;background:#eaece997;transform:rotate(-52deg);margin:0 -7px}.tally span{opacity:.72}.circle{border-radius:50%;width:var(--button);height:var(--button);border:1px solid #faf4df7a;background:#08121d33;flex-shrink:0}.circle svg{width:23px;height:23px}
#places{display:grid;grid-template-columns:repeat(6,minmax(0,1fr));gap:clamp(10px,1.1vw,28px);scrollbar-width:none}.card{isolation:isolate;border-radius:5px;overflow:hidden;position:relative;justify-content:flex-start;align-items:flex-end;gap:10px;height:var(--navh);padding:clamp(10px,1.1vw,24px) clamp(10px,1.18vw,28px);font-size:clamp(14px,1.12vw,24px);font-weight:500;letter-spacing:.09em;text-shadow:0 1px 6px #07111bcd;background:#172530}.card img,.card:after,.card:before{width:100%;height:100%;position:absolute;inset:0;pointer-events:none}.card img{object-fit:cover;z-index:-3;transition:transform .45s,opacity .35s;opacity:.8}.card:before{content:'';z-index:-1;background:linear-gradient(180deg,transparent 13%,rgba(6,14,21,.1) 38%,rgba(5,10,16,.79) 100%)}.card:after{content:'';border-radius:inherit;box-shadow:inset 0 0 0 1px #e0e8ec2d}.card .mono{font-size:.78em;line-height:1.85;letter-spacing:.045em;color:#e2e6e8b8}.card[aria-current=true] img{opacity:1}.card[aria-current=true]:after{box-shadow:inset 0 0 0 2px var(--gold)}.card[aria-current=true] .mono{color:var(--gold)}.card[aria-current=true] .mark{display:block;position:absolute;left:clamp(12px,1.2vw,28px);top:13%;width:17px;height:3px;background:var(--gold)}
@media (hover:hover){.tool:hover{color:var(--gold)}.circle:hover,.secondary:hover{background:#fdfcfa22;border-color:#fbf8ed}.primary:hover{background:#ffe0ac;transform:translateY(-2px)}.card:hover img,.mini:hover img{transform:scale(1.055);opacity:1}.card:hover:after{box-shadow:inset 0 0 0 1px #fff9}.card[aria-current=true]:hover:after{box-shadow:inset 0 0 0 2px var(--gold)}}
</style>
<style>
body:has(dialog[open]){overflow:hidden}dialog{padding:0;margin:0;width:100%;height:100%;max-height:100%;max-width:100%;background:#05090d;color:var(--ink);border:0;overflow:hidden}dialog[open]{display:grid;grid-template-rows:auto minmax(0,1fr) auto;gap:clamp(10px,1.9svh,24px);padding:clamp(12px,2.4svh,30px) clamp(18px,3.7vw,76px) clamp(16px,3svh,42px)}dialog::backdrop{background:#05090d}.viewerTop,.viewerFoot{gap:15px}.viewerTop h2{font-family:var(--serif);font-weight:600;font-size:clamp(20px,1.6vw,34px);letter-spacing:.08em}.viewTitle{display:flex;align-items:center;gap:19px}.viewTitle>span{font-family:var(--mono);font-size:clamp(12px,.88vw,17px);color:var(--gold);letter-spacing:.12em;border-right:1px solid var(--line);padding-right:17px}.viewActions{gap:22px;font-size:14px}.viewActions .circle{width:41px;height:41px;background:none}.viewActions .tool[aria-pressed=true]{color:var(--gold)}#stage{display:flex;align-items:center;justify-content:center;position:relative;height:100%;width:100%;min-height:0;min-width:0}#frame,#film{height:100%;width:100%;object-fit:contain;display:block;position:absolute;inset:0}#frame{cursor:zoom-in;touch-action:pan-y pinch-zoom}#film{outline-offset:-2px;background:#05090d}#stage .circle{position:absolute;top:50%;margin-top:calc(var(--button)/-2);background:#07121c8c;backdrop-filter:blur(6px)}#leftShot{left:0}#rightShot{right:0}#stage .circle:hover{background:#223543e6}#stage .circle[hidden]{display:none}#error{position:absolute;max-width:28em;padding:18px;background:#111e29;color:var(--ink)}.viewerFoot{min-height:clamp(58px,7.8svh,100px)}.caption{gap:22px}.caption #counter{color:var(--gold);white-space:nowrap;letter-spacing:.06em;font-size:clamp(12px,.96vw,18px)}#desc{font-size:clamp(14px,1.02vw,20px);line-height:1.6;letter-spacing:.04em}#meta{margin-top:4px;color:#b7c6ce;font-size:clamp(11px,.82vw,15px);letter-spacing:.07em}.panels{gap:clamp(5px,.65vw,14px);flex-shrink:0}.mini{height:clamp(42px,min(4.4vw,7.8svh),100px);aspect-ratio:16/10;position:relative;overflow:hidden;border-radius:3px;isolation:isolate}.mini img{width:100%;height:100%;object-fit:cover;opacity:.55;transition:transform .3s,opacity .2s}.mini[aria-current=true] img{opacity:1}.mini[aria-current=true]:after{position:absolute;inset:0;border:2px solid var(--gold);border-radius:3px;content:''}.mini svg{position:absolute;width:16px;height:16px;filter:drop-shadow(0 1px 4px #000)}.clean[open]{padding:0}.clean #stage{position:absolute;inset:0}.clean .viewerTop,.clean .viewerFoot,.clean #stage .circle{display:none}.clean #frame{cursor:zoom-out}#restore{display:none}.clean #restore{display:flex;position:absolute;top:20px;right:20px;background:#040a11aa;opacity:0;transition:opacity .25s}.clean.showTip #restore,.clean #restore:focus-visible,.clean #restore:hover{opacity:1}
@media(max-width:1100px){:root{--edge:4vw}.card{gap:7px;font-size:14px;letter-spacing:.05em}.intro{max-width:410px}.caption{gap:12px}.panels{gap:6px}.viewActions{gap:16px}.reader{padding:0}.tally{margin-right:5px}}
@media(max-width:900px){#places{gap:9px}.card .mono{display:none}.card{font-size:14px}.intro{max-width:370px}.hero{margin-bottom:5.5svh}.mini{height:auto;width:min(7.6vw,86px)}.readout{max-width:170px}.viewerFoot{flex-direction:column;gap:13px}.caption{width:100%;justify-content:center;text-align:center}.mini{width:min(12vw,90px)}#desc{font-size:14px}#meta{font-size:11px}.viewerTop h2{font-size:19px}.viewTitle{gap:12px}.viewTitle>span{padding-right:12px}}
@media(max-width:690px){:root{--edge:5.4vw;--button:43px;--navh:clamp(62px,10svh,98px)}#exhibit{padding-top:max(17px,env(safe-area-inset-top));padding-bottom:max(17px,env(safe-area-inset-bottom))}.brand{gap:9px}.wordmark b{font-size:19px;letter-spacing:.08em}.brandMark{width:42px;height:38px}.wordmark span,.tools i{display:none}.tools{gap:15px;font-size:13px}.tool{gap:7px}.tool svg{width:20px;height:20px}.issues{display:none}#landscape{height:68%;mask-image:linear-gradient(black 0%,black 58%,transparent 100%)}#veil{background:linear-gradient(180deg,rgba(3,10,17,.5),transparent 19%,transparent 28%,rgba(8,15,22,.68) 50%,var(--base) 68%)}#deck{margin-top:24svh}.hero{position:relative;display:block;margin-bottom:clamp(18px,3.4svh,40px)}.intro{max-width:100%}.intro p{font-size:14px;line-height:1.75;max-width:34em;letter-spacing:.03em}.eyebrow{font-size:11px;gap:10px}.eyebrow:before{width:25px}h1{font-size:clamp(37px,10vw,55px);margin:8px 0 13px}.buttons{gap:12px;margin-top:20px}.cta{font-size:14px;min-height:45px;flex:1;padding:0 12px;gap:8px}.cta .mono{font-size:11px}.facts{position:absolute;right:0;top:23px;gap:10px}.reading{padding-right:12px}.reading strong{font-size:clamp(19px,5vw,27px)}.reading small{font-size:10px;line-height:1.4;margin-bottom:3px}.reading em{font-size:12px}.reading:after{width:4px}.reading:before{width:8px;right:-1px}.rank{display:none}#places{grid-template-columns:repeat(3,minmax(0,1fr));gap:9px}.card{padding:8px 10px;font-size:13px;letter-spacing:.05em;gap:5px}.card .mono{display:block;font-size:10px}.card[aria-current=true] .mark{left:11px;width:14px;height:2px}dialog[open]{padding:12px 12px max(20px,env(safe-area-inset-bottom))}.viewTitle>span{display:none}.viewActions{gap:12px}.viewActions .tool{font-size:12px}.viewActions .circle{width:35px;height:35px}.viewTitle h2{font-size:17px;letter-spacing:.04em}.viewerFoot{gap:20px;min-height:146px}.caption{flex-direction:column;gap:6px}.caption #counter{font-size:11px}#desc{font-size:14px}.panels{width:100%;justify-content:center}.mini{width:14.1vw}.viewActions .fs{display:none}#stage .circle{width:37px;height:37px;top:auto;bottom:2px;background:#101c27a6}.clean[open]{padding:0}}
@media(max-width:370px){.card .mono,.cta .mono{display:none}.brandMark{width:32px}.tools{gap:7px}.tool{font-size:12px}.intro p{font-size:13px}.viewActions{gap:6px}.viewActions .tool svg{display:none}.viewerTop{gap:6px}.viewActions .circle{width:31px;height:31px}.viewActions .circle svg{width:18px}.reading strong{font-size:17px}.wordmark b{font-size:16px}}
@media(max-height:665px) and (min-width:691px){:root{--navh:clamp(64px,14svh,99px);--button:40px}#exhibit{padding-block:18px}#deck{margin-top:8svh}h1{font-size:clamp(40px,8.2svh,54px);margin:7px 0 10px}.intro p{font-size:14px;line-height:1.65}.buttons{margin-top:16px}.hero{margin-bottom:4.5svh}.card{padding:9px}.brandMark{height:37px;width:44px}.eyebrow{font-size:11px}.facts{gap:18px}.reading strong{font-size:29px}.viewActions .circle{width:34px;height:34px}.viewerFoot{gap:8px;min-height:40px;flex-direction:row}.caption{text-align:left;justify-content:flex-start;gap:9px}.mini{width:6.75vw;height:auto}.viewActions{gap:14px}#desc{font-size:12px}#meta{display:none}dialog[open]{padding:8px 16px;gap:6px}.clean[open]{padding:0}}
@media(max-height:500px) and (orientation:landscape){:root{--navh:58px;--edge:4vw;--button:35px}#exhibit{padding-block:9px}#deck{margin-top:13px}.hero{margin-bottom:14px;display:flex}.intro p{display:none}.intro h1{font-size:38px;margin:5px 0}.buttons{margin-top:10px;gap:8px}.cta{font-size:12px;min-height:36px;padding:0 14px}.facts{position:static;gap:12px}.reading strong{font-size:22px}.rank{display:flex}.brandMark{height:33px;width:37px}#places{grid-template-columns:repeat(6,minmax(0,1fr));gap:6px}.card{padding:7px;font-size:12px}.card .mono{display:none}#landscape{height:100%;mask-image:none}#veil{background:linear-gradient(90deg,#03101ba8,transparent 65%),linear-gradient(180deg,#04101b66,transparent 30%,#040b1366 62%,#080f16)}.viewerFoot{min-height:0;gap:9px;flex-direction:row}.caption{gap:12px;flex-direction:row;text-align:left;justify-content:flex-start}.panels{width:auto}.mini{width:6.4vw}#meta{display:none}#desc{font-size:11px}.viewActions .tool{min-height:28px}.viewActions .circle{width:28px;height:28px}dialog[open]{padding:7px 12px;gap:6px}.clean[open]{padding:0}}
@media(prefers-reduced-motion:reduce){*,*::before,*::after{animation:none!important;transition:none!important;scroll-behavior:auto!important}}
</style>
<style>
.miniLabel{display:none}#summary{text-wrap:balance}.card img,.mini img{filter:saturate(1.06)}.card:before{background:linear-gradient(180deg,transparent 12%,rgba(6,14,21,.08) 37%,rgba(5,10,16,.84) 100%)}
@media(min-aspect-ratio:4/3) and (min-width:900px){#landscape .plate:first-of-type{transform:scale(1.145);transform-origin:left 36%}}
@media(min-aspect-ratio:2/1){#landscape .plate:first-of-type{transform:scale(1.1);transform-origin:left 8%;object-position:50% 14%!important}}
@media(min-width:691px) and (max-aspect-ratio:1/1){#landscape{height:min(83%,100vw);mask-image:linear-gradient(black 60%,transparent 100%)}#veil{background:linear-gradient(180deg,#07121e5c,transparent 21%,transparent 33%,#080f166e 52%,#080f16 81%),linear-gradient(90deg,#06111d52,#050f1900 75%)}.hero{margin-bottom:clamp(32px,4.8vh,66px)}.intro{max-width:410px}.intro p{font-size:15px}#places{gap:10px}.card{padding:10px 8px;font-size:14px;justify-content:center}.card[aria-current=true] .mark{left:10px;top:11px}.cta{min-height:52px}.facts{gap:24px}.rank{gap:9px}.rank .circle{height:49px;width:49px}.reading strong{font-size:32px}.brandMark{width:50px;height:45px}.tools{gap:19px}}
@media(max-width:690px) and (orientation:portrait){#landscape{height:min(69%,117vw);mask-image:linear-gradient(black 60%,transparent 100%)}#landscape .plate:first-of-type{object-position:51% center!important}#veil{background:linear-gradient(180deg,#05101c77,transparent 19%,transparent 30%,#080f1688 49%,#080f16 70%)}#deck{margin-top:27svh}}
@media(max-aspect-ratio:1/1) and (min-height:620px){dialog[open]:not(.clean){padding:clamp(12px,2.4svh,26px) max(14px,3.3vw) clamp(16px,3.6svh,48px);gap:clamp(18px,3svh,36px);background:linear-gradient(#0b141d 0%,#070e14 54%,#0c151d 100%)}.viewerFoot{flex-direction:column;gap:clamp(14px,2.65vh,32px);min-height:auto}.caption{width:100%;justify-content:flex-start;gap:20px;text-align:left;flex-direction:row;padding:0 3px}.caption #counter{font-size:clamp(12px,1.8vw,17px);border-right:1px solid #ffffff40;padding-right:18px;line-height:2.3}#desc{font-size:clamp(14px,2.2vw,20px)}#meta{font-size:clamp(11px,1.65vw,15px)}.panels{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:clamp(7px,1.42vw,18px);width:100%}.mini{width:100%;height:min(15vw,11svh);aspect-ratio:auto;border-radius:4px;background:#111f2a}.mini img{opacity:.87}.miniLabel{position:absolute;bottom:0;left:0;width:100%;display:block;background:linear-gradient(transparent,#040a12d9);padding:22px 0 9px 12px;color:#f7f7f1;text-shadow:0 1px 4px #000;font-size:clamp(11px,1.8vw,16px);text-align:left;letter-spacing:.08em}.mini[aria-current=true] .miniLabel{color:var(--gold)}.mini svg{width:17px;height:17px;bottom:10px;right:10px;z-index:2}.mini[aria-current=true]:after{border-width:2px}#stage .circle{top:50%;bottom:auto;width:44px;height:44px;margin-top:-22px;background:#030b1499}#leftShot{left:8px}#rightShot{right:8px}.viewActions .circle{width:36px;height:36px}.viewActions #close:focus:not(:focus-visible){outline:none}.viewerTop h2{font-size:clamp(17px,3vw,22px)}#stage{align-self:center}#frame,#film{width:100%;height:auto;max-height:100%;top:50%;transform:translateY(-50%)}.clean[open] #frame{width:100%;height:100%;max-height:none}}
@media(max-width:540px) and (orientation:portrait){.caption{gap:12px}.caption #counter{padding-right:12px}.miniLabel{padding:18px 0 6px 7px}.mini svg{width:12px;height:12px;bottom:7px;right:7px}#stage .circle{width:34px;height:34px;margin-top:-17px}#stage .circle svg{width:18px}#leftShot{left:4px}#rightShot{right:4px}.viewActions{gap:11px}.viewerTop{gap:6px}.viewActions .tool{font-size:12px;letter-spacing:.02em}.viewActions .tool svg{width:15px;height:15px}.viewActions .circle{width:31px;height:31px}.viewActions .circle svg{width:17px;height:17px}.viewerTop h2{font-size:16px}.viewerFoot{gap:17px}.viewActions .tool{gap:4px}}
@media(max-width:380px){.mini svg{display:none}.viewActions .tool svg{display:none}.viewActions{gap:8px}.viewerTop h2{font-size:15px}}
</style>
<style>
@media(max-width:690px) and (orientation:portrait) and (max-height:770px){#deck{margin-top:19svh}#landscape{height:min(61%,100vw)}.hero{margin-bottom:20px}.intro p{font-size:13px}.buttons{margin-top:15px}.cta{min-height:40px}.facts{top:25px}}
@media(max-height:585px) and (orientation:portrait){#deck{margin-top:13svh}.intro p{display:none}.card{height:54px}.hero{margin-bottom:14px}#places{gap:6px}}
@media(max-width:475px) and (orientation:portrait){#places .card{justify-content:center;padding-inline:4px}.tools{gap:9px}.reading small{letter-spacing:.08em}.reading strong{letter-spacing:-.06em}}
@media(min-aspect-ratio:17/10){.intro p{max-width:27em}}
@media(min-width:691px) and (max-width:820px){.tools{gap:15px}.viewActions{gap:14px}.eyebrow{letter-spacing:.08em}}
@media(min-aspect-ratio:1/1) and (max-width:820px){.viewerFoot{flex-direction:row}.caption{justify-content:start;text-align:left}.panels .mini{width:6.8vw}}
</style>
</head>
<body>
<svg class="defs" aria-hidden="true" xmlns="http://www.w3.org/2000/svg"><defs>
 <symbol id="i-logo" viewBox="0 0 64 54"><g transform="rotate(-26 32 27)"><path d="M13 27a19 19 0 0 1 38 0M13.7 32a19 19 0 0 0 36.6 0"/><path d="M11.8 22.6C5.7 23.9 2 25.7 2 27.8c0 4.3 13.4 7.6 30 7.6s30-3.3 30-7.6c0-2.1-3.7-3.9-9.8-5.2" stroke="var(--gold)"/></g><path d="M15 32l11-13 8 9 6-7 7 9" stroke-width="2.3"/><circle cx="51" cy="7" r="2.7" stroke="none" fill="var(--gold)"/></symbol>
 <symbol id="i-play" viewBox="0 0 24 24"><path d="M5 3.9a1.45 1.45 0 0 1 2.2-1.25l13.5 8.1a1.45 1.45 0 0 1 0 2.5l-13.5 8.1A1.45 1.45 0 0 1 5 20.1z" fill="currentColor" stroke="none"/></symbol>
 <symbol id="i-album" viewBox="0 0 24 24"><rect x="5.5" y="3" width="16" height="15" rx="2"/><circle cx="10.5" cy="8" r="1.1"/><path d="M5.5 15l4-4 3.5 3.5 4.5-5 4 4M2 7v12a2.3 2.3 0 0 0 2.3 2.3H17"/></symbol>
 <symbol id="i-list" viewBox="0 0 24 24"><path d="M3 5h17M3 11h10M3 17h8"/><path d="M16 13l6 4-6 4z" fill="currentColor" stroke-width="1.2"/></symbol>
 <symbol id="i-fs" viewBox="0 0 24 24"><path d="M8 3H3v5m13-5h5v5M8 21H3v-5m13 5h5v-5"/></symbol>
 <symbol id="i-small" viewBox="0 0 24 24"><path d="M3 8h5V3m13 5h-5V3M3 16h5v5m13-5h-5v5"/></symbol>
 <symbol id="i-x" viewBox="0 0 24 24"><path d="M5 5l14 14M19 5 5 19"/></symbol>
 <symbol id="i-next" viewBox="0 0 24 24"><path d="M4 12h16m-7-7 7 7-7 7"/></symbol>
 <symbol id="i-back" viewBox="0 0 24 24"><path d="M20 12H4m7-7-7 7 7 7"/></symbol>
 <symbol id="i-eye" viewBox="0 0 24 24"><path d="M2 12S6 5 12 5s10 7 10 7-4 7-10 7S2 12 2 12z"/><circle cx="12" cy="12" r="3"/></symbol>
</defs></svg>
<main id="exhibit" aria-label="母星纪行">
 <div id="landscape" aria-hidden="true"></div><div id="veil" aria-hidden="true"></div>
 <header>
  <div class="brand"><svg class="brandMark" aria-hidden="true"><use href="#i-logo"/></svg><div class="wordmark"><b>母星纪行</b><span>VOXELCRAFT</span></div></div>
  <div class="tools"><button id="reel" class="tool" title="依次播放六个地点的实机短片"><svg aria-hidden="true"><use href="#i-list"/></svg>连播短片</button><i></i><button class="tool fs" aria-label="全屏展示" title="全屏展示 (F)"><svg class="expand"><use href="#i-fs"/></svg><svg class="shrink"><use href="#i-small"/></svg></button></div>
 </header>
 <section id="deck" aria-label="地点导览">
  <section class="hero" aria-labelledby="title">
   <div class="intro">
    <div id="copy" aria-live="polite" aria-atomic="true"><div class="eyebrow"><span id="english"></span></div><h1 id="title"></h1><p id="summary"></p></div>
    <div class="buttons"><button class="cta primary" id="watch"><svg aria-hidden="true"><use href="#i-play"/></svg>播放短片<span class="mono" id="duration"></span></button><button class="cta secondary" id="album"><svg aria-hidden="true"><use href="#i-album"/></svg>浏览图集<span class="mono" id="count"></span></button></div>
   </div>
   <div class="facts"><div class="reading"><small id="metric"></small><strong id="number"></strong><em id="unit"></em></div>
    <div class="rank"><div class="tally mono" aria-hidden="true"><b id="current"></b><i></i><span>06</span></div><button class="circle" id="prev" aria-label="上一地点" title="上一地点 (←)"><svg><use href="#i-back"/></svg></button><button class="circle" id="next" aria-label="下一地点" title="下一地点 (→)"><svg><use href="#i-next"/></svg></button></div>
   </div>
  </section>
  <nav id="places" aria-label="六处地标"></nav>
 </section>
</main>
<dialog id="viewer" aria-labelledby="viewerName" aria-describedby="desc">
 <div class="viewerTop"><div class="viewTitle"><span id="category"></span><h2 id="viewerName"></h2></div>
  <div class="viewActions"><button class="tool" id="playAll" aria-pressed="false"><svg aria-hidden="true"><use href="#i-list"/></svg><span>连播</span></button><button class="tool" id="noUI" title="隐藏图集界面 (H)"><svg aria-hidden="true"><use href="#i-eye"/></svg>纯净看图</button><button class="tool" id="swap"></button><button class="tool fs" aria-label="全屏展示" title="全屏展示 (F)"><svg class="expand"><use href="#i-fs"/></svg><svg class="shrink"><use href="#i-small"/></svg></button><button class="circle" id="close" autofocus aria-label="返回首页" title="返回首页 (Esc)"><svg><use href="#i-x"/></svg></button></div>
 </div>
 <div id="stage"><img id="frame" alt="" title="轻触画面隐藏或显示界面"><video id="film" playsinline controls muted preload="metadata" hidden></video><button id="leftShot" class="circle" aria-label="上一张" title="上一张 (←)"><svg><use href="#i-back"/></svg></button><button id="rightShot" class="circle" aria-label="下一张" title="下一张 (→)"><svg><use href="#i-next"/></svg></button><p id="error" role="alert" hidden>浏览器无法播放这段短片。请使用支持 WebM 的浏览器打开。</p></div>
 <div class="viewerFoot"><div class="caption" aria-live="polite" aria-atomic="true"><div id="counter" class="mono"></div><div><p id="desc"></p><p id="meta"></p></div></div><nav id="strip" class="panels" aria-label="切换影像"></nav></div>
 <button class="circle" id="restore" aria-label="显示图集界面" title="显示图集界面 (H)"><svg><use href="#i-small"/></svg></button>
</dialog>
<noscript>请启用浏览器的 JavaScript，以便查看离线图集和短片。</noscript>
<script id="catalog" type="application/json">@@CATALOG@@</script>
<script>
'use strict';
const $=id=>document.getElementById(id), $$=selector=>[...document.querySelectorAll(selector)];
const {places,assets,levels}=JSON.parse($('catalog').textContent);$('catalog').remove();
const viewer=$('viewer'),film=$('film'),frame=$('frame'),num=n=>String(n).padStart(2,'0');
const urlCache=new Map(),icon=name=>`<svg aria-hidden="true"><use href="#i-${name}"/></svg>`;
function localURL(id){
 if(!urlCache.has(id)){
  const [mime,text]=assets[id],bytes=atob(text),bin=new Uint8Array(bytes.length);
  for(let i=0;i<bytes.length;i++)bin[i]=bytes.charCodeAt(i);
  urlCache.set(id,URL.createObjectURL(new Blob([bin],{type:mime})));delete assets[id];
 }
 return urlCache.get(id);
}
// Each size was filtered at export. Match physical display pixels, including
// the part clipped by object-fit:cover, before asking the browser to resize.
function imageLevel(key,width){
 const choices=levels[key],target=width*(window.devicePixelRatio||1);
 // Keep a native match exact. Otherwise give bilinear interpolation some
 // headroom so that the last few percent of rescaling don't soften edges.
 const selected=choices.find(([size])=>size===Math.round(target)||size>=target*1.13)||choices[choices.length-1];
 return selected[1];
}
function stageLevel(key){
 const {width,height}=$('stage').getBoundingClientRect();
 return width&&height?imageLevel(key,Math.min(width,height*16/9)):key;
}
function fitImage(img){
 if(img.hidden||!img.isConnected)return;
 const {width,height}=img.getBoundingClientRect();
 if(!width||!height)return;
 const key=img.dataset.key,span=img===frame?Math.min(width,height*16/9):Math.max(width,height*16/9);
 const id=imageLevel(key,span);
 if(img.dataset.level!==id){img.dataset.level=id;img.src=localURL(id)}
}
const imageSizes=typeof ResizeObserver==='function'
 ?new ResizeObserver(entries=>{for(const entry of entries)fitImage(entry.target)}):null;
function pic(key){
 const img=new Image();
 img.alt='';img.width=16;img.height=9;img.dataset.key=key;
 imageSizes?.observe(img);
 return img;
}
function fitAll(){
 for(const img of $$('img[data-key]'))fitImage(img);
}
window.addEventListener('resize',fitAll,{passive:true});
function watchDensity(){
 matchMedia(`(resolution: ${window.devicePixelRatio||1}dppx)`).addEventListener?.('change',()=>{
  fitAll();watchDensity();
 },{once:true});
}
watchDensity();
const button=(name,label,action)=>{const b=document.createElement('button');b.className=name;b.setAttribute('aria-label',label);b.title=label;b.onclick=action;return b};
const wrap=(i,n)=>(i%n+n)%n,moveOK=()=>!matchMedia('(prefers-reduced-motion:reduce)').matches;
let index=0,shot=0,mode='home',chain=false,uiTimer,swipeStart=null,ignoreClickUntil=0;
const cards=[],plates=[];
places.forEach((p,i)=>{
 const key=p.cover||p.shots[0][0],card=button('card',p.name,()=>showSite(i)),photo=pic(key);
 photo.style.objectPosition=p.focus;photo.className='plate';plates.push(photo);$('landscape').append(photo);
 const miniature=pic(key);miniature.style.objectPosition=p.focus;
 card.innerHTML=`<span class="mark"></span><span class="mono">${num(i+1)}</span><span>${p.name}</span>`;card.prepend(miniature);cards.push(card);$('places').append(card);
});
function showSite(n){
 const last=index;index=wrap(n,places.length);const p=places[index];
 for(let i=0;i<places.length;i++){cards[i].setAttribute('aria-current',i===index?'true':'false');plates[i].classList.toggle('current',i===index)}
 for(const [id,text] of Object.entries({title:p.name,english:p.code,summary:p.description,metric:p.measure,number:p.value,unit:p.unit,current:num(index+1),duration:'0:'+num(Math.round(p.seconds)),count:p.shots.length+' 张'}))$(id).textContent=text;
 if(last!==index&&!viewer.open&&moveOK())$('copy').animate([{opacity:.1,transform:'translateY(7px)'},{opacity:1,transform:'translateY(0)'}],{duration:340,easing:'ease-out'});
 if(!viewer.open&&document.activeElement?.classList.contains('card'))cards[index].focus({preventScroll:true});
}
function normalView(){viewer.classList.remove('clean','showTip');clearTimeout(uiTimer)}
function flashControls(){if(viewer.classList.contains('clean')){clearTimeout(uiTimer);viewer.classList.add('showTip');uiTimer=setTimeout(()=>viewer.classList.remove('showTip'),1700)}}
function toggleClean(){if(mode!=='photos')return;if(viewer.classList.contains('clean')){normalView();$('noUI').focus({preventScroll:true})}else{viewer.classList.add('clean');flashControls()}if(!imageSizes)fitAll()}
function setChain(enable){chain=enable;$('playAll').setAttribute('aria-pressed',String(enable));$('playAll').querySelector('span').textContent=enable?'连播中':'连播';$('playAll').title=enable?'关闭连播':'从这里连续播放至最后一站'}
function initViewer(target){
 const isFilm=target==='films';mode=target;normalView();$('error').hidden=true;
 $('category').textContent=isFilm?'实机短片':'实机图集';$('playAll').hidden=!isFilm;$('noUI').hidden=isFilm;
 $('swap').innerHTML=isFilm?icon('album')+'看图集':icon('play')+'看短片';
 frame.hidden=isFilm;film.hidden=!isFilm;$('leftShot').hidden=isFilm;$('rightShot').hidden=isFilm;
 if(!isFilm){film.pause();film.removeAttribute('src');film.load();setChain(false)}
 for(const img of $$('#strip img'))imageSizes?.unobserve(img);
 $('strip').replaceChildren();$('strip').setAttribute('aria-label',isFilm?'选择短片':'选择照片');
 const keys=isFilm?places.map(p=>[p.cover||p.shots[0][0],p.name]):places[index].shots;
 keys.forEach(([key,caption],i)=>{
  const mini=button('mini',(isFilm?'播放':'查看')+num(i+1)+' · '+caption,()=>isFilm?playFilm(i):showShot(i));
  mini.append(pic(key));if(isFilm)mini.insertAdjacentHTML('beforeend',icon('play')+`<span class="miniLabel">${caption}</span>`);else mini.insertAdjacentHTML('beforeend',`<span class="miniLabel mono">${num(i+1)}</span>`);$('strip').append(mini);
 });
 if(!viewer.open)viewer.showModal();
 viewer.dataset.mode=target;
 if(!imageSizes)fitAll();
}
function setCaption(n,description,detail){
 $('viewerName').textContent=places[index].name;$('desc').textContent=description;$('meta').textContent=detail;
 const panels=$$('.mini');$('counter').textContent=num(n+1)+' / '+num(panels.length);panels.forEach((b,i)=>b.setAttribute('aria-current',i===n?'true':'false'));
 if(document.activeElement?.classList.contains('mini'))panels[n].focus({preventScroll:true});
}
function showShot(n){
 const p=places[index];shot=wrap(n,p.shots.length);const [key,desc,alt]=p.shots[shot];
 frame.dataset.key=key;frame.alt=desc;
 frame.width=16;frame.height=9;
 const id=stageLevel(key);
 frame.dataset.level=id;frame.src=localURL(id);
 imageSizes?.observe(frame);
 setCaption(shot,desc,`海拔 ${alt.toLocaleString('zh-CN')} m`);
 if(moveOK())frame.animate([{opacity:.58},{opacity:1}],{duration:240});
}
function photos(){initViewer('photos');showShot(0)}
function playFilm(n){
 showSite(n);const p=places[index];$('error').hidden=true;
 setCaption(index,p.filmName,`实机录制　·　${p.seconds.toFixed(1)} 秒　·　无声`);
 film.setAttribute('aria-label',p.name+'实机短片');film.poster=localURL(stageLevel(p.cover||p.shots[0][0]));film.src=localURL(p.clip);
 film.play().catch(e=>{if(e.name==='NotSupportedError'&&mode==='films')$('error').hidden=false});
}
function videos(n,all=false){initViewer('films');setChain(all);playFilm(n)}
film.addEventListener('ended',()=>{if(mode!=='films'||!chain)return;if(index<places.length-1)playFilm(index+1);else setChain(false)});
film.addEventListener('error',()=>{if(mode==='films'&&film.hasAttribute('src'))$('error').hidden=false});
function advance(delta){if(mode==='photos')showShot(shot+delta);else if(mode==='films')playFilm(index+delta);else showSite(index+delta)}
$('prev').onclick=$('leftShot').onclick=()=>advance(-1);$('next').onclick=$('rightShot').onclick=()=>advance(1);
$('album').onclick=photos;$('watch').onclick=()=>videos(index);$('reel').onclick=()=>videos(0,true);
$('swap').onclick=()=>mode==='photos'?videos(index):photos();$('playAll').onclick=()=>{setChain(!chain);if(chain&&film.ended)playFilm(index===places.length-1?0:index)};
$('close').onclick=()=>viewer.close();viewer.addEventListener('cancel',e=>{if(viewer.classList.contains('clean')){e.preventDefault();toggleClean()}});
viewer.addEventListener('close',()=>{mode='home';normalView();film.pause();film.removeAttribute('src');film.load();setChain(false)});
$('noUI').onclick=$('restore').onclick=toggleClean;frame.onclick=()=>{if(performance.now()>ignoreClickUntil)toggleClean()};viewer.onpointermove=flashControls;
async function toggleFull(){try{if(document.fullscreenElement)await document.exitFullscreen();else if(document.fullscreenEnabled)await document.documentElement.requestFullscreen()}catch{syncFull()}}
function syncFull(){const name=document.fullscreenElement?'退出全屏':'全屏展示';$$('.fs').forEach(b=>{b.hidden=!document.fullscreenEnabled;b.setAttribute('aria-label',name);b.title=name+' (F)'})}
$$('.fs').forEach(b=>b.onclick=toggleFull);document.addEventListener('fullscreenchange',syncFull);syncFull();
document.addEventListener('keydown',e=>{
 if(e.metaKey||e.ctrlKey||e.altKey||e.defaultPrevented||e.isComposing)return;
 const k=e.key.toLowerCase();if(e.target===film&&['arrowleft','arrowright',' ','home','end'].includes(k))return;
 if(k==='arrowleft'||k==='arrowright'){e.preventDefault();advance(k==='arrowleft'?-1:1)}
 else if(k==='f'){e.preventDefault();toggleFull()}
 else if(mode==='photos'&&k==='h'){e.preventDefault();toggleClean()}
 else if(mode==='films'&&(k==='k'||(k===' '&&(!e.target.matches('button:focus-visible')||e.target===$('close'))))){e.preventDefault();if(film.paused)film.play().catch(()=>{});else film.pause()}
 else if(mode==='home'&&/^[1-6]$/.test(k))showSite(Number(k)-1);
});
document.addEventListener('touchstart',e=>{swipeStart=e.touches.length===1&&mode!=='films'&&!e.target.closest('button')?e.touches[0]:null},{passive:true});
document.addEventListener('touchend',e=>{if(!swipeStart)return;const x=e.changedTouches[0].clientX-swipeStart.clientX,y=e.changedTouches[0].clientY-swipeStart.clientY;swipeStart=null;if(Math.abs(x)>55&&Math.abs(x)>1.7*Math.abs(y)){ignoreClickUntil=performance.now()+350;advance(x<0?1:-1)}},{passive:true});
showSite(0);fitAll();
</script>
</body>
</html>
