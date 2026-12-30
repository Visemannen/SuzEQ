"use strict";
const id = key => document.getElementById(key);
const root = document.documentElement;
const editor = id("editor"), seek = id("seek"), play = id("play"), film = id("film");
const reduced = matchMedia("(prefers-reduced-motion: reduce)");
const skins = ["Classic","Tape","Skiffer","Walnut","Folio","Pulse"];
const paints = ["#54d4ee","#cb491e","#758699","#ffa460","#f5f6ff","#b8dc8f"];
const numbers = n => String(n).padStart(2,"0");
const series = (name,count=33) => Array.from({length:count},(_,n)=>name+"-"+n);
// Every beat belongs to one stereo guitar session. The caption sits outside
// the capture. Menus and recalls are discrete, never crossfaded EQ states.
const chapters = [
    ["Tone","A · Warm strum",[
        ["Body at 155 Hz",series("body"),"A wide 2.5 dB lift at 155 Hz adds body to the guitar."],
        ["Tame the pick",series("bite"),"A more focused 2.5 dB cut at 3.4 kHz softens the pick attack."]
    ]],
    ["Saturation","A · Warm strum",[
        ["Saturation · Drive",series("drive",25),"Drive rises to 9 dB with Mix at 30%. The little wave is SuzEQ’s own example."]
    ]],
    ["Presets","Demo presets",[
        ["Visual preview",["finger","open"],"Two example presets appear against the current curve. Snapshot A stays active."],
        ["EQ difference",["difference"],"The graph shows Open strum minus the EQ in A. Saturation and output level are separate."],
        ["Preview B",["overlay"],"Open strum is loaded into B. The dashed line previews its EQ while A is still active."]
    ]],
    ["Band Solo","B · Open strum",[
        ["Sweep band 7",series("solo"),"The listening range sweeps across the low mids. Band 7 stays put until Solo is released."],
        ["Cut at 315 Hz",series("cut",19),"Band 7 lands at 315 Hz. Gain then falls to −3.5 dB."],
        ["Narrow the cut",series("focus",16),"The cut stays at 315 Hz and −3.5 dB. Raising Q from 2.4 to 8 narrows the range around it."]
    ]],
    ["Mid & Side","B · Open strum",[
        ["Mid · Pick attack",["mid"],"The cut at 4.6 kHz now affects only Mid, softening the pick attack in the centre."],
        ["Side · More air",["side",...series("air",23)],"A gentle high shelf at 10 kHz lifts Side while the cut in Mid stays in place."]
    ]],
    ["Snapshots","Stereo guitar",[
        ["Two versions",["slots-b","slots-a","save"],"The two snapshots keep the EQ, channel choices and saturation for each version."]
    ]],
    ["Pairs & A/B","Stereo guitar",[
        ["Save the pair",["pairs","pinned"],"The two snapshots are linked as a saved pair and pinned to the toolbar."],
        ["Compare curves",["trace"],"The dashed line previews A’s Side EQ while B is active."],
        ["B · Open strum",["bright"],"With the preview off, B shows its Mid and Side edits."],
        ["A · Warm strum",["warm"],"The pinned shortcut switches to the warmer version."]
    ]]
];
// Timing belongs to this silent edit. No tempo is sent to SuzEQ.
const fps=25;
// Let each adjustment settle before reframing, with a longer look at A/B.
const holds = {...Object.fromEntries(series("drive",24).map(f=>[f,2])),
               "body-32":4,"bite-32":13,"drive-0":1,"drive-24":40,
               finger:22,open:26,difference:32,overlay:25,
               "solo-32":4,"cut-0":16,"cut-18":6,"focus-15":45,
               mid:25,side:14,"air-22":27,"slots-b":23,"slots-a":23,save:20,
               pairs:24,pinned:26,trace:30,bright:27,warm:62,"return-0":12};
const timeline = [], starts = [];
chapters.forEach(([,scene,actions],i)=>{
    starts.push(timeline.length);
    for(const [title,frames,note] of actions){
        for(const frame of frames){
            const hold=holds[frame]??1;
            for(let j=0;j<hold;j++)timeline.push({i,frame,scene,title,note,tick:j});
        }
    }
});
const entries=starts.map((start,i)=>start+[2,3,0,2,0,0,0][i]);
// Match A's captured graph to the next take before the toolbar comes back
// into view. The two gain moves are recorded edits, not a plug-in reset.
const returnAt=timeline.length;
for(const [n,frame] of series("return",32).entries()){
    const label=n<6?timeline[returnAt-1]:timeline[0];
    for(let tick=0;tick<(holds[frame]??1);tick++)
        timeline.push({...label,frame,note:"The next take brings bands 16 and 5 back to 0 dB.",tick});
}
// Land on the opening capture, with its caption, before the clock wraps.
timeline.push(timeline[0]);
// Each move starts and ends on a complete composition in the native editor.
// The aperture stays fixed. Only the source rectangle changes during a move.
const firstTick=frame=>timeline.findIndex(t=>t.frame===frame);
function crop(left,top,height){
    const width=height*47/26;
    return [left,top,width,height];
}
const full=crop(0,0,1040);
// Keep a single focal length. These are the native edges of the graph
// and the full Saturation panel in a 1880 x 1040 editor capture.
const graphTop=146, graphHeight=698, graphRight=1860;
const treble=crop(graphRight-graphHeight*47/26,graphTop,graphHeight);
const sweep=crop(20,graphTop,graphHeight);
const matchGraph=crop(303,graphTop,graphHeight);
const moves=[
    [starts[1]-48,starts[1]-2,full,treble],
    [starts[2]-39,starts[2]-1,treble,full],
    [entries[3]+2,entries[3]+42,full,sweep],
    [starts[4]-45,starts[4]-1,sweep,treble],
    [starts[5]-42,starts[5]-1,treble,full],
    [returnAt-56,returnAt-17,full,matchGraph],
    [returnAt+4,returnAt+41,matchGraph,full]
];
function cameraEnabled(){
    return root.dataset.stage==="light"&&root.dataset.look==="03"&&!reduced.matches;
}
function interpolate(from,to,u){
    if(from===to)return from;
    if(u<=0)return from;
    if(u>=1)return to;
    const k=u*u*(3-2*u);
    // Ease magnification logarithmically and anchor the pan to the same
    // progress. Two shots sharing an edge keep that edge perfectly still.
    const delta=to[3]-from[3];
    const p=delta===0?k:from[3]*Math.expm1(k*Math.log(to[3]/from[3]))/delta;
    return from.map((v,i)=>v+(to[i]-v)*p);
}
function framing(t){
    if(!cameraEnabled())return full;
    for(const [a,b,from,to] of moves){
        if(t<=a)return from;
        if(t<b)return interpolate(from,to,(t-a)/(b-a));
    }
    return full;
}
// Pausing freezes the native capture immediately. Only the camera settles
// to the nearer end of its move. Resume from there without a framing jump.
function moveAt(t){
    return moves.find(([a,b])=>a<t&&t<b);
}
function restingFrame(t){
    const move=moveAt(t);
    if(!move||!cameraEnabled())return framing(t);
    const [a,b,from,to]=move;
    return t<(a+b)/2?from:to;
}
let cameraTime=0,motion,settling=null,pickup=null;
function viewport(t){
    if(!cameraEnabled())return full;
    if(!playing)return settling??restingFrame(t);
    if(pickup&&t>=pickup.start&&t<pickup.end)
        return interpolate(pickup.from,pickup.to,(t-pickup.start)/(pickup.end-pickup.start));
    return framing(t);
}
const reframe=captures.camera(editor,()=>viewport(cameraTime));
function pause(){
    const origin=viewport(cameraTime);
    stop();
    if(!cameraEnabled()||waiting||!moveAt(cameraTime))return;
    const dest=restingFrame(cameraTime),begin=performance.now();
    settling=origin;
    // A throttled tab may not receive another animation frame during the
    // settling interval. Still commit the final composition on time.
    timer=setTimeout(()=>{
        cancelAnimationFrame(motion);
        settling=null;
        reframe();
    },240);
    function finish(now){
        const u=Math.min(1,Math.max(0,(now-begin)/240));
        settling=u<1?interpolate(origin,dest,u):null;
        reframe();
        if(u<1)motion=requestAnimationFrame(finish);
        else clearTimeout(timer);
    }
    motion=requestAnimationFrame(finish);
}
// Fill in the camera movement between native frames. Never run ahead
// of the next capture, including while waiting for a slow download.
function moveCamera(){
    cancelAnimationFrame(motion);
    if(!playing||!visible||document.hidden||!cameraEnabled())return;
    const at=position,begin=performance.now(),duration=frameDuration;
    const before=viewport(at),after=viewport(at+1);
    if(before.every((v,i)=>v===after[i]))return;
    function draw(now){
        if(!playing||!visible||document.hidden)return;
        const f=Math.max(0,Math.min(1,(now-begin)/duration));
        cameraTime=at+f;
        reframe();
        if(f<1)motion=requestAnimationFrame(draw);
    }
    motion=requestAnimationFrame(draw);
}
for(const [field,tag] of [["title","strong"],["scene","span"]]){
    for(const label of new Set(timeline.map(t=>t[field]))){
        const measure=document.createElement(tag);
        measure.textContent=label;
        measure.setAttribute("aria-hidden","true");
        id("topic").after(measure);
    }
}
// Optional framing studies follow the displayed frame, including seeks,
// pauses and slow downloads. The background stays still during the opening and comparison.
const screenArea=film.parentElement;
function frameStage(){
    if(!root.dataset.stage||root.dataset.look!=="03"||reduced.matches)return;
    const ease=(a,b)=>.5-.5*Math.cos(Math.PI*Math.max(0,Math.min(1,(position-a)/(b-a))));
    const begin=starts[1],solo=starts[3]+fps,channels=starts[4],sat=starts[5],end=starts[6]-1;
    if(root.dataset.stage==="light"){
        screenArea.style.setProperty("--glow",ease(begin,solo)*(1-ease(sat,end)));
        screenArea.style.setProperty("--travel",(-43+86*ease(begin,sat))+"%");
    }else{
        const push=ease(begin,channels)*(1-ease(channels,end));
        screenArea.style.setProperty("--lens",1+.032*push);
        screenArea.style.setProperty("--distance",1+.064*push);
    }
}
const time = t=>"0:"+numbers(Math.floor(t===timeline.length-1?timeline.length/fps:t/fps));
const path = (skin,frame)=>"frames/"+skin+"/"+frame+".png";
let skin = "Walnut", position=0, chapter=-1, timer, playing=false, visible=true;
seek.max=timeline.length-1;
function makeButton(parent,text,action){
    const button=document.createElement("button");
    button.textContent=text;
    button.onclick=action;
    parent.append(button);
    return button;
}
function mark(buttons,index){
    buttons.forEach((button,n)=>button.setAttribute("aria-pressed",n===index));
}
const steps=chapters.map(([name],i)=>{
    const b=makeButton(document.querySelector(".steps"),name,()=>{
        const resume=playing;
        stop();
        position=entries[i];
        if(resume)start();
        else render();
    });
    b.dataset.number=numbers(i+1);
    return b;
});
const swatches=skins.map((name,i)=>{
    const b=makeButton(id("swatches"),"",()=>choose(i));
    b.setAttribute("aria-label",name);
    b.title=name;
    b.style.setProperty("--paint",paints[i]);
    return b;
});
const strips=matchMedia("(max-width:980px) and (min-height:501px), (max-width:980px) and (orientation:portrait)");
strips.addEventListener("change",()=>neighbours(true));
let wingsReady=false;
function neighbours(immediate=false){
    if(root.dataset.look!=="03")return;
    const i=skins.indexOf(skin);
    [...id("wings").children].forEach((button,n)=>{
        const name=skins[(i+(n?1:-1)+skins.length)%skins.length];
        if(wingsReady||immediate){
            const img=button.firstChild;
            img.toggleAttribute("data-strip",strips.matches);
            img.src=path(name,strips.matches?(n?"left":"right"):"eq");
        }
        button.title=name;
        button.onclick=()=>choose(skins.indexOf(name));
    });
}
function choose(index){
    if(skin!==skins[index])wingsReady=true;
    skin=skins[(index+skins.length)%skins.length];
    id("skinName").textContent=skin;
    mark(swatches,skins.indexOf(skin));
    neighbours();
    showStory(story);
    render();
}
id("prev").onclick=()=>choose(skins.indexOf(skin)-1);
id("next").onclick=()=>choose(skins.indexOf(skin)+1);
document.querySelector(".selector").onkeydown=e=>{
    if(!["ArrowRight","ArrowLeft"].includes(e.key))return;
    e.preventDefault();
    choose(skins.indexOf(skin)+(e.key==="ArrowRight"?1:-1));
    swatches[skins.indexOf(skin)].focus();
};

// A slow connection can stretch the timing but never skips a frame.
// A newer click or seek supersedes a pending image, including a skin switch.
let revision=0,waiting=false;
const returnPrefetch=new Map([
    [firstTick("bright"),[1,10]],
    [firstTick("warm"),[15,20]],
    [returnAt-33,[25,31]]
]);
function ahead(){
    if(!playing||!visible||document.hidden)return;
    // Start loading the lead-in while A and B are still on screen.
    for(const n of returnPrefetch.get(position)??[])captures.warm(skin,"return-"+n);
    for(const k of [1,2,4,8,12,18,25,32])captures.warm(skin,timeline[(position+k)%timeline.length].frame);
}
async function render(){
    clearTimeout(timer);
    if(!playing){
        // A skin switch or seek supersedes a pending pause animation.
        cancelAnimationFrame(motion);
        settling=null;
    }
    const token=++revision;
    const {i,frame,scene,title,note}=timeline[position];
    const changed=editor.dataset.capture!==skin+"/"+frame;
    if(changed){
        waiting=true;
        try{
            const data=await captures.read(skin,frame);
            if(token!==revision)return;
            // Fit the original to the new framing before drawing this frame.
            cameraTime=position;
            frameStage();
            captures.display(editor,data,skin,frame);
            id("poster").hidden=true;
            editor.setAttribute("aria-label","SuzEQ 2.0 in "+skin+" — "+title);
            id("error").hidden=true;
        }catch{
            if(token!==revision)return;
            waiting=false;
            stop();
            id("error").hidden=false;
            return;
        }
    }else{
        frameStage();
        const previous=viewport(cameraTime);
        cameraTime=position;
        if(!playing||viewport(cameraTime).some((v,n)=>v!==previous[n]))reframe();
    }
    waiting=false;
    if(i!==chapter){
        chapter=i;
        mark(steps,i);
    }
    if(id("note").textContent!==note)id("note").textContent=note;
    if(id("scene").textContent!==scene)id("scene").textContent=scene;
    if(id("topic").textContent!==title)id("topic").textContent=title;
    seek.value=position;
    seek.setAttribute("aria-valuetext",title+" · "+time(position));
    seek.style.setProperty("--pct",100*position/seek.max+"%");
    id("clock").textContent=time(position)+" / "+time(+seek.max);
    ahead();
    schedule(false);
    moveCamera();
}
function label(){
    play.title=playing?"Pause tour":"Play silent tour";
    play.setAttribute("aria-label",play.title);
    film.setAttribute("aria-label",play.title);
    play.querySelector("path").setAttribute("d",playing?"M4 3h4v14H4zm8 0h4v14h-4z":"M5 2l13 8-13 8z");
}
function stop(){
    cancelAnimationFrame(motion);
    settling=pickup=null;
    clearTimeout(timer);
    playing=false;
    label();
}
// Drawing and decoding take time as well. Schedule against the clock
// instead of adding that cost to every frame. Never skip or rush a frame
// to catch up with a late download.
const period=1000/fps;
let deadline=0,frameDuration=period;
function schedule(reset=true){
    clearTimeout(timer);
    if(!playing||!visible||document.hidden||waiting)return;
    const now=performance.now();
    // Ease the opening if the connection is still fetching the next sheets.
    // Once buffered, the cut runs at full pace. Keep every captured frame.
    const short=position>0&&position<starts[1]&&[1,3,6,9].some(
        n=>!captures.buffered(skin,timeline[position+n].frame));
    const target=short?60:period;
    frameDuration+=Math.max(-4,Math.min(7,target-frameDuration));
    if(reset)deadline=now;
    deadline=Math.max(deadline+frameDuration,now+frameDuration*.85);
    timer=setTimeout(tick,deadline-now);
}
function tick(){
    position=(position+1)%timeline.length;
    render();
}
function start(){
    cancelAnimationFrame(motion);
    const move=moveAt(position);
    pickup=move&&cameraEnabled()?{start:position,end:move[1],from:viewport(cameraTime),to:move[3]}:null;
    settling=null;
    playing=true;
    label();
    deadline=performance.now();
    frameDuration=period;
    ahead();
    render();
}
play.onclick=()=>playing?pause():start();
seek.onpointerdown=()=>{stop();reframe()};
seek.oninput=()=>{stop();position=+seek.value;render()};
document.addEventListener("visibilitychange",()=>schedule());
new IntersectionObserver(([entry])=>{visible=entry.isIntersecting;schedule()}).observe(editor);
reduced.addEventListener("change",()=>{if(reduced.matches)stop();else frameStage();reframe()});

let x=0,swipe=false;
film.onpointerdown=e=>{
    if(e.button!==0)return;
    x=e.clientX;
    swipe=false;
    film.setPointerCapture(e.pointerId);
};
film.onpointerup=e=>{
    if(!film.hasPointerCapture(e.pointerId))return;
    swipe=Math.abs(e.clientX-x)>40;
    if(swipe)choose(skins.indexOf(skin)+(e.clientX<x?1:-1));
};
film.onclick=e=>{if(!swipe||!e.detail)play.click();swipe=false};

// Only the selected close-up runs, once, when it is actually on screen.
// Snapshot changes are discrete in SuzEQ. Keep A and B visible long enough to compare.
const stories=[...document.querySelectorAll(".stories article")];
const sequences={
    voice:series("voice"),ring:[...series("ring"),"ring-33"],
    sides:series("sides"),warmth:series("warmth"),
    compare:["compare-0","compare-1","compare-0"]
};
let story=0, clipTimer, inView=false, partlyVisible=false, clipStep=0, activeClip=false;
const pages=stories.map((card,i)=>{
    const crop=makeButton(card,"",()=>{if(i===story)showStory(i,true)});
    crop.className="closeup";
    const title=card.querySelector("h3").textContent;
    crop.title="Play close-up · "+title;
    crop.setAttribute("aria-label",crop.title);
    const image=document.createElement("canvas");
    image.setAttribute("aria-hidden","true");
    crop.append(image);
    const button=makeButton(id("pagination"),"",()=>showStory(i));
    button.setAttribute("aria-label",title);
    return button;
});
let clipRevision=0;
async function scheduleClip(){
    clearTimeout(clipTimer);
    const token=++clipRevision;
    if(!partlyVisible||document.hidden)return;
    const card=stories[story];
    const frames=sequences[card.dataset.clip];
    const image=card.querySelector("canvas"),frame=frames[clipStep];
    try{
        const data=await captures.read(skin,frame);
        if(token!==clipRevision)return;
        captures.display(image,data,skin,frame);
        image.style.visibility="visible";
    }catch{
        if(token===clipRevision)activeClip=false;
        return;
    }
    if(!inView)return;
    if(!activeClip||clipStep>=frames.length-1){activeClip=false;return}
    for(const k of [1,8])if(frames[clipStep+k])captures.warm(skin,frames[clipStep+k]);
    const wait=card.dataset.clip==="compare"?(clipStep===0?620:950):1000/16;
    clipTimer=setTimeout(()=>{clipStep++;scheduleClip()},wait);
}
// Every article occupies the same grid cell, including the reserved image
// space. Observe that fixed area once, even when switching examples rapidly.
const clipObserver=new IntersectionObserver(entries=>{
    partlyVisible=entries.at(-1).isIntersecting;
    inView=entries.at(-1).intersectionRatio>=.5;
    scheduleClip();
},{threshold:[0,.5]});
clipObserver.observe(stories[0].querySelector(".closeup"));
// Browsing or scrolling shows the static result. Only the image plays it.
function showStory(index,replay=false){
    story=(index+stories.length)%stories.length;
    const card=stories[story];
    const frames=sequences[card.dataset.clip];
    activeClip=replay;
    clipStep=activeClip?0:frames.length-1;
    if(!inView)card.querySelector("canvas").style.visibility="hidden";
    stories.forEach((s,i)=>s.setAttribute("aria-hidden",i!==story));
    mark(pages,story);
    scheduleClip();
}
document.addEventListener("visibilitychange",scheduleClip);
reduced.addEventListener("change",()=>{if(reduced.matches)showStory(story)});
id("back").onclick=()=>showStory(story-1);
id("forward").onclick=()=>showStory(story+1);
id("learn").onkeydown=e=>{
    if(!["ArrowLeft","ArrowRight"].includes(e.key))return;
    e.preventDefault();
    showStory(story+(e.key==="ArrowRight"?1:-1));
    pages[story].focus({preventScroll:true});
};
const deck=document.querySelector(".stories");
let origin;
deck.onpointerdown=e=>{
    if(e.pointerType==="mouse"||!e.isPrimary)return;
    origin=e.clientX;
    e.target.setPointerCapture(e.pointerId);
};
deck.onpointerup=e=>{
    if(!e.target.hasPointerCapture(e.pointerId))return;
    const delta=e.clientX-origin;
    if(Math.abs(delta)>40)showStory(story+(delta<0?1:-1));
};
for(const button of document.querySelectorAll("footer [aria-controls]")){
    const dialog=id(button.getAttribute("aria-controls"));
    button.onclick=()=>{dialog.showModal();dialog.scrollTop=0};
    dialog.querySelector("button").onclick=()=>dialog.close();
    dialog.onclick=e=>{
        const r=dialog.getBoundingClientRect();
        if(e.target===dialog&&(e.clientX<r.left||e.clientX>r.right||e.clientY<r.top||e.clientY>r.bottom))
            dialog.close();
    };
}

// A local file link can open text in the current tab despite the download
// attribute. Use the same bytes from the build for local previews only.
const checksums=document.querySelector("a[data-checksums]");
if(checksums && location.protocol==="file:"){
    checksums.addEventListener("click",event=>{
        if(event.ctrlKey||event.metaKey||event.altKey||event.shiftKey)return;
        event.preventDefault();
        const file=document.createElement("a");
        file.href="data:application/octet-stream;base64,"+checksums.dataset.checksums;
        file.download=checksums.download;
        file.click();
    });
}

// Compare layouts without losing the selected skin or the current tour frame.
const links=[...document.querySelectorAll("nav a")];
function layout(index){
    root.dataset.look=numbers(index+1);
    reframe();
    frameStage();
    links.forEach((link,n)=>{
        if(n===index)link.setAttribute("aria-current","page");
        else link.removeAttribute("aria-current");
    });
    neighbours();
}
links.forEach((link,i)=>link.onclick=e=>{
    if(e.ctrlKey||e.shiftKey||e.metaKey||e.altKey)return;
    e.preventDefault();
    layout(i);
    location.hash="design-"+numbers(i+1);
});
const initial=+root.dataset.look-1;
function fromHash(){
    if(links.length && /^#design-0[123]$/.test(location.hash))layout(Number(location.hash.slice(-1))-1);
    else if(!location.hash)layout(initial);
}
window.addEventListener("hashchange",fromHash);
layout(initial);
fromHash();
choose(skins.indexOf(skin));
// Render the poster without starting playback or prefetching the tour.
label();
// Give the selected skin priority over the two neighbours.
setTimeout(()=>{wingsReady=true;neighbours()},0);
