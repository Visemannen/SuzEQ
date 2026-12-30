"use strict";
// This decoder only copies original, unscaled pixels. It has no drawing
// primitives for curves, controls or effects. Works on file: and static hosts.
const captures=(()=>{
    const scripts=new Map(),images=new Map(),available=new WeakSet();
    function lookup(skin){
        if(window.suzFrames?.[skin])return Promise.resolve(window.suzFrames[skin]);
        if(!scripts.has(skin)){
            const node=document.createElement("script");
            node.src="frames/"+skin+"/index.js";
            scripts.set(skin,new Promise((resolve,reject)=>{
                node.onload=()=>resolve(window.suzFrames[skin]);
                node.onerror=()=>{scripts.delete(skin);reject(Error("Missing capture index"))};
                document.head.append(node);
            }));
        }
        return scripts.get(skin);
    }
    function load(skin,name){
        const src="frames/"+skin+"/"+name+".png";
        let ready=images.get(src);
        if(ready)images.delete(src);
        else ready=new Promise((resolve,reject)=>{
            const image=new Image();
            image.onload=()=>{available.add(ready);resolve(image)};
            image.onerror=()=>{images.delete(src);reject(Error("Missing capture sheet"))};
            image.src=src;
        });
        images.set(src,ready);
        if(images.size>7)images.delete(images.keys().next().value);
        return ready;
    }
    async function read(skin,frame){
        const index=await lookup(skin);
        const [key,sheet,start,places]=index[frame];
        const [base,patch]=await Promise.all([load(skin,key),sheet&&load(skin,sheet)]);
        return {base,patch,start,places};
    }
    function paint(view,{base,patch,start,places},skin,frame){
        const w=base.naturalWidth,h=base.naturalHeight;
        if(view.width!==w||view.height!==h){view.width=w;view.height=h}
        const ctx=view.getContext("2d");
        ctx.clearRect(0,0,w,h);
        ctx.drawImage(base,0,0);
        if(patch){
            const tile=64,columns=patch.naturalWidth/tile,across=Math.ceil(w/tile);
            for(let i=0;i<places.length;i++){
                const n=start+i,dest=places[i];
                ctx.drawImage(patch,n%columns*tile,Math.floor(n/columns)*tile,tile,tile,
                              dest%across*tile,Math.floor(dest/across)*tile,tile,tile);
            }
        }
        view.dataset.capture=skin+"/"+frame;
    }
    function warm(skin,frame){
        // A failed preload is retried when playback actually needs it.
        read(skin,frame).catch(()=>{});
    }
    function buffered(skin,frame){
        const [key,sheet]=window.suzFrames[skin][frame];
        const has=name=>available.has(images.get("frames/"+skin+"/"+name+".png"));
        return has(key)&&(!sheet||has(sheet));
    }
    // Keep an exact master. A browser's default canvas scaling can sample
    // too few pixels when a 1880px view is fitted into a small phone screen.
    const masters=new WeakMap();
    const cameras=new WeakMap();
    function fit(view){
        const master=masters.get(view);
        const density=devicePixelRatio*(window.visualViewport?.scale||1);
        const cssWidth=view.getBoundingClientRect().width;
        if(!cssWidth)return;
        const w=Math.min(master.width,Math.ceil(cssWidth*density));
        const h=Math.round(master.height*w/master.width);
        if(view.width!==w||view.height!==h){view.width=w;view.height=h}
        const [x,y,width,height]=cameras.get(view)?.()??[0,0,master.width,master.height];
        const ctx=view.getContext("2d");
        ctx.imageSmoothingQuality="high";
        ctx.clearRect(0,0,w,h);
        const scale=cameras.has(view)?master.width/1880:1;
        ctx.drawImage(master,x*scale,y*scale,width*scale,height*scale,0,0,w,h);
    }
    const resize=new ResizeObserver(entries=>{
        for(const entry of entries)fit(entry.target);
    });
    window.visualViewport?.addEventListener("resize",()=>{
        for(const view of document.querySelectorAll("canvas"))if(masters.has(view))fit(view);
    });
    function display(view,data,skin,frame){
        if(!masters.has(view)){
            masters.set(view,document.createElement("canvas"));
            resize.observe(view);
        }
        const master=masters.get(view);
        paint(master,data,skin,frame);
        fit(view);
        view.dataset.capture=master.dataset.capture;
    }
    // Reframe from the original capture, never from a previous screen draw.
    function camera(view,area){
        cameras.set(view,area);
        return ()=>{if(masters.has(view))fit(view)};
    }
    return {read,paint,display,camera,warm,buffered};
})();
