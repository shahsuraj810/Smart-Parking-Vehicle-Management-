const $ = (id) => document.getElementById(id);
const pages = ["dashboard","entry","vehicles","slots","history"];
let currentSlots = [];
function notice(message, kind="success") {
  const n=$("notice"); n.textContent=message; n.className="notice "+kind;
  window.scrollTo({top:0,behavior:"smooth"}); setTimeout(()=>n.classList.add("hidden"),4500);
}
async function api(url, options={}) {
  const response=await fetch(url,options);
  const data=await response.json();
  if(!response.ok || !data.ok) throw new Error(data.message||"Request failed");
  return data;
}
function post(url, form) {
  return api(url,{method:"POST",headers:{"Content-Type":"application/x-www-form-urlencoded"},body:new URLSearchParams(form)});
}
function showPage(page) {
  pages.forEach(p=>$(p+"-page").classList.toggle("hidden",p!==page));
  document.querySelectorAll(".nav-link").forEach(b=>b.classList.toggle("active",b.dataset.page===page));
  $("page-title").textContent=({dashboard:"Dashboard",entry:"Vehicle Entry",vehicles:"Parked Vehicles",slots:"Parking Slots",history:"Exit History"})[page];
  if(page==="entry") fillSlotSelect();
  refresh();
}
async function refresh() {
  try {
    const [s,v,h]=await Promise.all([api("/api/slots"),api("/api/vehicles"),api("/api/history")]);
    currentSlots=s.slots;
    $("total-slots").textContent=s.total; $("available-slots").textContent=s.available;
    $("occupied-slots").textContent=s.occupied; $("parked-count").textContent=v.vehicles.length;
    renderSlots("mini-slots",s.slots); renderSlots("all-slots",s.slots);
    renderVehicles(v.vehicles); renderHistory(h.history); fillSlotSelect();
  } catch(e) { notice(e.message,"error"); }
}
function renderSlots(id, slots) {
  $(id).innerHTML=slots.map(x=>`<div class="slot ${x.status==="occupied"?"occupied":""}">${x.slot}<small>${x.status}</small></div>`).join("");
}
function fillSlotSelect() {
  const select=$("slot-select"); if(!select)return;
  const available=currentSlots.filter(s=>s.status==="available");
  const old=select.value;
  select.innerHTML='<option value="">Select an available slot</option>'+available.map(s=>`<option value="${s.slot}">${s.slot}</option>`).join("");
  if(available.some(s=>s.slot===old))select.value=old;
}
function renderVehicles(list) {
  const q=($("vehicle-search")?.value||"").toLowerCase();
  const filtered=list.filter(v=>v.plate.toLowerCase().includes(q)||v.owner.toLowerCase().includes(q));
  $("vehicles-body").innerHTML=filtered.length?filtered.map(v=>`<tr><td>${escapeHtml(v.plate)}<br><span class="pill">${escapeHtml(v.type)}</span></td><td>${escapeHtml(v.owner)}</td><td>${escapeHtml(v.slot)}</td><td>${escapeHtml(v.entry)}</td><td><button class="exit-btn" data-exit="${escapeHtml(v.plate)}">Record exit</button></td></tr>`).join(""):'<tr><td colspan="5">No active parked vehicles found.</td></tr>';
}
function renderHistory(list) {
  $("history-body").innerHTML=list.length?list.map(v=>`<tr><td>${escapeHtml(v.plate)}<br><span class="pill">${escapeHtml(v.type)}</span></td><td>${escapeHtml(v.owner)}</td><td>${escapeHtml(v.slot)}</td><td>${escapeHtml(v.entry)}</td><td>${escapeHtml(v.exit)}</td><td>₹${Number(v.fee).toFixed(2)}</td></tr>`).join(""):'<tr><td colspan="6">No completed parking sessions yet.</td></tr>';
}
function escapeHtml(value) {
  return String(value??"").replace(/[&<>"']/g,c=>({"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;","'":"&#39;"}[c]));
}
document.querySelectorAll(".nav-link").forEach(b=>b.addEventListener("click",()=>showPage(b.dataset.page)));
document.querySelectorAll("[data-go]").forEach(b=>b.addEventListener("click",()=>showPage(b.dataset.go)));
$("entry-form").addEventListener("submit",async e=>{
  e.preventDefault(); const form=Object.fromEntries(new FormData(e.target).entries());
  try { const result=await post("/api/entry",form); e.target.reset(); notice(result.message); showPage("vehicles"); }
  catch(err){notice(err.message,"error");}
});
$("vehicles-body").addEventListener("click",async e=>{
  const button=e.target.closest("[data-exit]"); if(!button)return;
  const plate=button.dataset.exit;
  if(!confirm(`Record exit for ${plate}? This will calculate the parking fee.`))return;
  try { const result=await post("/api/exit",{plate}); notice(`${result.message} Parking fee: ₹${Number(result.fee).toFixed(2)}. Slot ${result.slot} is now available.`); refresh(); }
  catch(err){notice(err.message,"error");}
});
$("vehicle-search").addEventListener("input",()=>api("/api/vehicles").then(v=>renderVehicles(v.vehicles)));
$("today").textContent=new Date().toLocaleDateString(undefined,{weekday:"short",day:"numeric",month:"short",year:"numeric"});
showPage("dashboard");
setInterval(refresh,15000);
