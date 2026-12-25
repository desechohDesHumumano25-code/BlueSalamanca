(() => {
"use strict";
const ORIGIN="http://127.0.0.1:47653", URL=ORIGIN+"/prueba.html";
if(window!==window.top||location.href!==URL)return;
const client=crypto.randomUUID(), root=document.createElement("div");
root.style.cssText="position:fixed;inset:0;z-index:2147483647;pointer-events:none";
const shadow=root.attachShadow({mode:"closed"});
shadow.innerHTML=`<style>
:host{all:initial}*{box-sizing:border-box}.panel{pointer-events:auto;position:absolute;right:18px;bottom:18px;background:#13231a;color:#eafbe8;border:1px solid #a4ed4e;border-radius:12px;padding:14px;width:260px;box-shadow:0 6px 26px #0008;font:14px system-ui}b{display:block;color:#b5f446;margin-bottom:5px}input{width:100%;font:inherit;background:#0c1711;color:#fff;border:1px solid #526c51;border-radius:6px;padding:7px;margin-top:8px}button{font:inherit;background:#b5f446;color:#142419;border:0;border-radius:6px;padding:7px 10px;cursor:pointer;margin-top:8px}button[disabled]{opacity:.5;cursor:default}.cursor{position:absolute;left:0;top:0;transform:translate(-100px,-100px);pointer-events:none;transition:transform .24s ease-out;filter:drop-shadow(0 2px 3px #0009);display:none}.cursor.active{display:block}.cursor span{position:absolute;top:27px;left:18px;background:#b5f446;color:#13231a;border-radius:4px;padding:3px 7px;white-space:nowrap;font:700 12px system-ui}.status{font-size:12px;overflow-wrap:anywhere;margin-top:7px;color:#9ac9aa}</style>
<div class="cursor"><svg width="32" height="40" viewBox="0 0 32 40"><path d="M2 2L2 32L12 23L19 37L24 34L17 20L29 19Z" fill="#b5f446" stroke="#142419" stroke-width="2" stroke-linejoin="round"/></svg><span>Salamanca</span></div>
<div class="panel"><b>● Salamanca · Puntero Verde</b><div>Conexión local, solo esta pestaña</div><input type="password" autocomplete="off" spellcheck="false" placeholder="Código del CMD"><button class="connect">Conectar</button> <button class="pause" disabled>Pausar</button><div class="status">Desconectado</div></div>`;
document.documentElement.append(root);
const $=id=>shadow.querySelector(id), input=$("input"), connect=$(".connect"), pause=$(".pause"), status=$(".status"), cursor=$(".cursor");
let token="", running=false, timer=null, generation=0, lastAck=null, tokenAtStart="";
function valid(){return location.href===URL && root.isConnected;}
async function api(path,data,credential=token){
 const response=await fetch(ORIGIN+"/api/"+path,{method:"POST",headers:{"Authorization":"Bearer "+credential,"Content-Type":"application/json"},body:JSON.stringify({client,...data}),cache:"no-store",credentials:"omit",referrerPolicy:"no-referrer",redirect:"error"});
 const payload=await response.json();
 if(!response.ok)throw Error(payload.error||"HTTP "+response.status);
 return payload;
}
function setStatus(s){status.textContent=s;}
function count(id){const n=document.getElementById(id);return n?Number(n.textContent):-1;}
function sleep(ms){return new Promise(r=>setTimeout(r,ms));}
async function act(cmd,epoch){
 const target=document.getElementById("target");
 const fail=reason=>({id:cmd.id,state:"rejected",error:reason});
 if(Date.now()>cmd.expires||!running||generation!==epoch||!valid()||!(target instanceof HTMLButtonElement)||target.disabled)return fail("destino no disponible");
 const before=document.activeElement, focused=document.hasFocus(), r=target.getBoundingClientRect();
 if(r.width<=0||r.height<=0||r.left<0||r.top<0||r.right>innerWidth||r.bottom>innerHeight)return fail("objetivo fuera de vista");
 const x=r.left+r.width/2,y=r.top+r.height/2;
 if(document.elementFromPoint(x,y)!==target)return fail("objetivo cubierto");
 cursor.classList.add("active");cursor.style.transform="translate("+x+"px,"+y+"px)";
 await sleep(320);
 if(Date.now()>cmd.expires||!running||generation!==epoch||!valid()||document.getElementById("target")!==target||target.disabled||document.elementFromPoint(x,y)!==target)return fail("destino cambiado");
 if(cmd.action==="click") target.click();else if(cmd.action!=="move")return fail("acción no admitida");
 return {id:cmd.id,state:"done",physical:count("physical"),green:count("green"),focusStable:before===document.activeElement,documentFocusedBefore:focused,documentFocusedAfter:document.hasFocus()};
}
async function poll(epoch){
 if(!running||epoch!==generation||!valid())return;
 try{
    if(lastAck){await api("ack",lastAck);lastAck=null;}
    const r=await api("poll",{});
    if(!running||epoch!==generation||!valid())return;
    if(r.command){lastAck=await act(r.command,epoch);if(!running||epoch!==generation)return;await api("ack",lastAck);setStatus("#"+lastAck.id+" · "+lastAck.state);lastAck=null;}
 }catch(e){await disconnect("Pausa: "+e.message);return;}
 if(running&&epoch===generation)timer=setTimeout(()=>poll(epoch),250);
}
async function disconnect(label="Pausado"){
 const t=token; running=false;generation++;clearTimeout(timer);token="";lastAck=null;cursor.classList.remove("active");connect.disabled=false;input.disabled=false;pause.disabled=true;setStatus(label);
 if(t)try{await api("disconnect",{},t);}catch{}
}
connect.addEventListener("click",async()=>{
 if(!valid()||running)return;
 token=input.value.trim();input.value="";if(!token){setStatus("Ingresá el código local");return;}
 connect.disabled=true;
 try{await api("connect",{});if(!valid()){await disconnect();return;}running=true;generation++;input.disabled=true;pause.disabled=false;setStatus("Conectado. Esperando orden de Salamanca.");poll(generation);}
 catch(e){await disconnect("No conectado: "+e.message);}
});
pause.addEventListener("click",()=>disconnect());
window.addEventListener("pagehide",()=>{running=false;generation++;clearTimeout(timer);});
})();