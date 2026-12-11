/* Renders only fields exported by runtime/state.json. */
(() => {
  'use strict';
  const URL='../runtime/state.json', INTERVAL=500, SLOTS=30, $=id=>document.getElementById(id);
  /* Slightly brighter projector-safe secondary text while retaining the dark theme. */
  document.documentElement.style.setProperty('--dim','#747474');
  const ids=['ticketsLeft','totalCapacity','activeClients','gateLimit','successOrders','failedOrders','timeoutOrders','maxActive','shmTickets','shmActive','shmSuccess','shmFailed','shmTimeout','shmReads','shmViolations','shmVip','shmDoubleBookings','resourceTickets','resourceCapacity','gateUsed','gateCapacity'];
  const d=Object.fromEntries(ids.map(id=>[id,$(id)])); let previousLogKey='';
  const set=(el,val)=>{if(el)el.textContent=val??'—'};
  const classFor=a=>({ENTER_GATE:'enter-gate',ACQUIRE_LOCK:'acquire-lock',BOOK_SUCCESS:'book-success',VIP_ENQUEUE:'vip-book',OUT_OF_STOCK:'out-of-stock',COLLISION:'collision',READ_STOCK:'read-stock',TIMEOUT:'timeout'}[a]||'');
  const knownProcesses = new Map();
  let lastTotalRequests = -1;

  function updateProcessFleet(logs, totalRequests) {
    if (totalRequests === 0 || (lastTotalRequests > 0 && totalRequests < lastTotalRequests)) {
      knownProcesses.clear();
    }
    lastTotalRequests = totalRequests;

    logs.forEach(x => {
      if (!x.pid) return;
      const pid = String(x.pid);
      const actionState = ({
        ENTER_GATE: 'gate',
        ACQUIRE_LOCK: 'critical',
        BOOK_SUCCESS: 'success',
        VIP_ENQUEUE: 'vip',
        OUT_OF_STOCK: 'failed',
        COLLISION: 'collision',
        READ_STOCK: 'reading',
        TIMEOUT: 'timeout'
      })[x.action];

      if (actionState) {
        const current = knownProcesses.get(pid);
        // Once reached a terminal state (success, vip, failed, collision, timeout, reading), preserve it
        if (current === 'success' || current === 'vip' || current === 'failed' || current === 'collision' || current === 'timeout' || current === 'reading') {
          return;
        }
        knownProcesses.set(pid, actionState);
      }
    });

    return knownProcesses;
  }

  function renderProcesses(logs, totalRequests) {
    const statesMap = updateProcessFleet(logs, totalRequests || 0);

    // Sort PIDs numerically so P20163, P20164, P20165 appear in orderly progression
    const sortedEntries = [...statesMap.entries()].sort((a, b) => Number(a[0]) - Number(b[0]));
    const totalSlots = Math.max(SLOTS, sortedEntries.length);

    const pool = $('processPool');
    pool.innerHTML = '';
    for (let i = 0; i < totalSlots; i++) {
      const [pid, state] = sortedEntries[i] || ['—', ''];
      const e = document.createElement('div');
      e.className = `process ${state}`;
      e.title = pid === '—' ? 'No observed PID' : `PID ${pid}: ${state || 'waiting'}`;
      e.textContent = pid === '—' ? '—' : `P${pid}`;
      pool.append(e);
    }

    const owner = sortedEntries.find(([, s]) => s === 'critical');
    set($('mutexState'), owner ? 'LOCKED' : 'OPEN');
    set($('mutexOwner'), owner ? `OWNER: P${owner[0]}` : 'OWNER: —');
    $('mutexPanel').classList.toggle('locked', !!owner);
    set($('criticalState'), owner ? `PROCESSING P${owner[0]}` : 'IDLE');
    $('criticalPanel').classList.toggle('busy', !!owner);
  }
  function permits(used,limit){const wrap=$('permitSlots');wrap.innerHTML='';const cap=Math.max(0,Number(limit)||0);for(let i=0;i<cap;i++){const e=document.createElement('span');e.className=`permit${i<used?' used':''}`;e.textContent=i<used?'●':'○';wrap.append(e)}set($('gateStatus'),cap===0?'WAITING FOR DATA':used>=cap?'FULL':'AVAILABLE')}
  function resource(left,total){const cap=Math.max(0,Number(total)||0),shown=Math.min(cap,20),available=Math.max(0,Math.min(Number(left)||0,shown));set($('ticketDots'),cap?`${'●'.repeat(available)}${'○'.repeat(Math.max(0,shown-available))}`:'—');$('inventoryFill').style.width=cap?`${Math.max(0,Math.min(100,left/cap*100))}%`:'0'}
  function corruption(left){const corrupted=Number(left)<0,metric=d.ticketsLeft.closest('.metric'),panel=$('inventoryFill').closest('.resource-panel'),fill=$('inventoryFill');metric.style.borderColor=corrupted?'#ff5c5c':'';metric.style.background=corrupted?'#241010':'';metric.querySelector('strong').style.color=corrupted?'#ff5c5c':'';panel.style.borderColor=corrupted?'#ff5c5c':'';fill.style.background=corrupted?'#ff5c5c':'';fill.style.width=corrupted?'100%':fill.style.width;let alert=$('resourceAlert');if(corrupted){if(!alert){alert=document.createElement('p');alert.id='resourceAlert';alert.style.cssText='margin:0 0 12px;color:#ff5c5c;font:600 .65rem "JetBrains Mono",monospace;letter-spacing:.06em';alert.textContent='× DATA CORRUPTED / OVER-SOLD';panel.querySelector('.progress').before(alert);if(!matchMedia('(prefers-reduced-motion: reduce)').matches)alert.animate([{opacity:1},{opacity:.25}],{duration:700,iterations:Infinity,easing:'steps(2,end)'})}}else if(alert){alert.remove()}}
  function renderLogs(logs){const box=$('logBody');if(!logs.length){box.className='log-empty';box.textContent='WAITING FOR BACKEND EVENTS…';return}const key=logs.map(x=>x.timestamp_us||`${x.timestamp}-${x.pid}-${x.action}`).join('|');box.innerHTML='';box.className='';logs.slice(-100).forEach(log=>{const row=document.createElement('div');row.className=`log-line ${classFor(log.action)}`;['timestamp','pid','action'].forEach((k,i)=>{const s=document.createElement('span');s.className=['time','pid','action'][i];s.textContent=k==='pid'?(log.pid?`PID ${log.pid}`:'PID —'):(log[k]||'—');row.append(s)});box.append(row)});if(key!==previousLogKey){$('logContainer').scrollTop=$('logContainer').scrollHeight;previousLogKey=key}set($('logCount'),`${logs.length} EVENTS`)}
  function renderSeats(seats) {
    const pool = $('seatPool');
    if (!pool) return;
    pool.innerHTML = '';
    const seatList = Array.isArray(seats) ? seats : [];
    if (!seatList.length) {
      pool.innerHTML = '<div style="color:var(--dim);font-size:.7rem;padding:12px">WAITING FOR SEAT INVENTORY DATA…</div>';
      return;
    }

    seatList.forEach(s => {
      const e = document.createElement('div');
      let statusClass = 'seat-free';
      let statusText = 'TRỐNG';
      if (s.status === 'BOOKED') {
        statusClass = s.is_vip ? 'seat-vip' : 'seat-booked';
        statusText = s.is_vip ? `★ VIP P${s.owner_pid}` : `✓ P${s.owner_pid}`;
      } else if (s.status === 'COLLIDED') {
        statusClass = 'seat-collided';
        statusText = `⚡ TRÙNG (${s.collisions || 2})`;
      } else if (s.status === 'HELD') {
        statusClass = 'seat-held';
        statusText = 'GIỮ CHỖ';
      }

      e.className = `seat-node ${statusClass}`;
      e.innerHTML = `<span class="seat-id">${s.code || ('A' + s.seat_id)}</span><span class="seat-info">${statusText}</span>`;
      pool.append(e);
    });

    const freeCount = seatList.filter(s => s.status === 'FREE').length;
    const bookedCount = seatList.filter(s => s.status === 'BOOKED').length;
    const collidedCount = seatList.filter(s => s.status === 'COLLIDED').length;
    set($('seatStats'), `CÒN TRỐNG: ${freeCount} / ĐÃ ĐẶT: ${bookedCount}${collidedCount ? ` / XUNG ĐỘT TRÙNG GHẾ: ${collidedCount}` : ''}`);
  }

  function render(s){const logs=Array.isArray(s.logs)?s.logs:[];const values={ticketsLeft:s.tickets_left,totalCapacity:s.total_capacity,activeClients:s.active_clients,gateLimit:s.gate_limit,successOrders:s.successful_orders,failedOrders:s.failed_orders,timeoutOrders:s.timeout_orders||0,maxActive:s.max_active_clients,shmTickets:s.tickets_left,shmActive:s.active_clients,shmSuccess:s.successful_orders,shmFailed:s.failed_orders,shmTimeout:s.timeout_orders||0,shmReads:s.total_reads||0,shmViolations:s.rw_violations||0,shmVip:s.vip_orders||0,shmDoubleBookings:s.double_booking_count||0,resourceTickets:s.tickets_left,resourceCapacity:s.total_capacity,gateUsed:s.active_clients,gateCapacity:s.gate_limit};Object.entries(values).forEach(([k,v])=>set(d[k],v));const status=$('serverStatus');status.classList.toggle('active',!!s.is_active);set(status.querySelector('.status-text'),s.is_active?'SYSTEM ONLINE':'SYSTEM IDLE');const sync=$('syncBadge');sync.classList.toggle('sync-on',!!s.sync_enabled);sync.classList.toggle('sync-off',!s.sync_enabled);set(sync.querySelector('.sync-text'),s.sync_enabled?'SYNC ON':'SYNC OFF');permits(Number(s.active_clients)||0,s.gate_limit);resource(s.tickets_left,s.total_capacity);corruption(s.tickets_left);renderProcesses(logs, s.total_requests);renderSeats(s.seats);renderLogs(logs);set($('lastUpdate'),`UPDATED ${new Date().toLocaleTimeString('vi-VN')}`)}
  function offline(){const status=$('serverStatus');status.classList.remove('active');set(status.querySelector('.status-text'),'SNAPSHOT OFFLINE');set($('lastUpdate'),'NO SNAPSHOT')}
  const poll=()=>fetch(URL,{cache:'no-store'}).then(r=>r.ok?r.json():Promise.reject()).then(render).catch(offline);
  /* Keep the theater structurally visible before the first backend snapshot. */
  renderProcesses([]);renderLogs([]);poll();setInterval(poll,INTERVAL);

  /* ================= Control Cockpit Integration ================= */
  const cockpitStatus = $('cockpitStatus');
  const termScreen = $('terminalScreen');
  const termToggle = $('terminalToggle');
  const termChevron = $('terminalChevron');

  if (termToggle) {
    termToggle.addEventListener('click', () => {
      const isHidden = termScreen.style.display === 'none';
      termScreen.style.display = isHidden ? 'block' : 'none';
      if (termChevron) termChevron.textContent = isHidden ? '▲ ẨN OUTPUT' : '▼ XEM OUTPUT CHI TIẾT';
    });
  }

  function setBusy(isBusy, statusMsg) {
    const btns = document.querySelectorAll('.btn-cockpit');
    btns.forEach(b => {
      if (b.id !== 'btnStopServer') b.disabled = isBusy;
    });
    if (cockpitStatus) {
      cockpitStatus.textContent = statusMsg || (isBusy ? 'EXECUTING PROCESS FLEET...' : 'READY — CLICK TO EXECUTE IPC PROCESSES');
      cockpitStatus.style.color = isBusy ? 'var(--amber)' : 'var(--muted)';
    }
  }

  function showTerminalOutput(text) {
    if (termScreen) {
      termScreen.textContent = text || 'No output recorded.';
      termScreen.style.display = 'block';
      if (termChevron) termChevron.textContent = '▲ ẨN OUTPUT';
      termScreen.scrollTop = termScreen.scrollHeight;
    }
  }

  function postApi(endpoint, data) {
    return fetch(endpoint, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(data)
    }).then(r => r.json());
  }

  function runDemo(type, label) {
    knownProcesses.clear();
    setBusy(true, `RUNNING ${label}...`);
    showTerminalOutput(`[SYNCGATE COCKPIT] Launching scenario: ${label}\nWaiting for process completion...`);
    postApi('/api/demo', { type })
      .then(res => {
        if (res.success) {
          showTerminalOutput(res.output);
          setBusy(false, `SCENARIO COMPLETED (Exit code: ${res.exit_code})`);
        } else {
          showTerminalOutput(`Error: ${res.error || 'Execution failed'}`);
          setBusy(false, `EXECUTION FAILED`);
        }
      })
      .catch(err => {
        showTerminalOutput(`Network/Server error: ${err.message}\nMake sure web_server.py is running!`);
        setBusy(false, `SERVER ERROR`);
      });
  }

  const btnSync = $('btnSyncDemo');
  if (btnSync) btnSync.addEventListener('click', () => runDemo('sync', 'SYNCHRONIZED DEMO (sync=1)'));

  const btnUnsync = $('btnUnsyncDemo');
  if (btnUnsync) btnUnsync.addEventListener('click', () => runDemo('unsync', 'RACE CONDITION DEMO (sync=0)'));

  const btnRW = $('btnRWDemo');
  if (btnRW) btnRW.addEventListener('click', () => runDemo('rw', 'READERS-WRITERS DEMO (15 R / 15 W)'));

  const btnTimeout = $('btnTimeoutDemo');
  if (btnTimeout) btnTimeout.addEventListener('click', () => runDemo('timeout', 'ANTI-DEADLOCK DEMO (sem_timedwait)'));

  const btnVIP = $('btnVIPDemo');
  if (btnVIP) btnVIP.addEventListener('click', () => runDemo('vip', 'PRIORITY HEAP VIP DEMO (PriorityQueue)'));

  const btnStop = $('btnStopServer');
  if (btnStop) {
    btnStop.addEventListener('click', () => {
      knownProcesses.clear();
      renderProcesses([], 0);
      renderLogs([]);
      setBusy(true, 'STOPPING SERVER DAEMON...');
      postApi('/api/server/stop', {})
        .then(res => {
          showTerminalOutput(res.message || 'Server stopped.');
          setBusy(false, 'SERVER STOPPED & IPC CLEANED');
        })
        .catch(err => {
          showTerminalOutput(`Error: ${err.message}`);
          setBusy(false, 'READY');
        });
    });
  }

  const btnCustomStart = $('btnStartCustomServer');
  if (btnCustomStart) {
    btnCustomStart.addEventListener('click', () => {
      knownProcesses.clear();
      renderProcesses([], 0);
      renderLogs([]);
      const tickets = Number($('cfgTickets').value) || 5;
      const gate = Number($('cfgGate').value) || 3;
      setBusy(true, `STARTING SERVER (Tickets: ${tickets}, Gate: ${gate})...`);
      postApi('/api/server/start', { tickets, gate, sync: 1 })
        .then(res => {
          showTerminalOutput(res.message || 'Server started successfully.');
          setBusy(false, `SERVER ONLINE (PID ${res.pid})`);
        })
        .catch(err => {
          showTerminalOutput(`Error: ${err.message}`);
          setBusy(false, 'READY');
        });
    });
  }

  const btnCustomFire = $('btnFireCustomClients');
  if (btnCustomFire) {
    btnCustomFire.addEventListener('click', () => {
      knownProcesses.clear();
      const tickets = Math.min(32, Math.max(1, Number($('cfgTickets').value) || 5));
      const gate = Number($('cfgGate').value) || 3;
      const clients = Number($('cfgClients').value) || 30;
      const readers = Number($('cfgReaders').value) || 0;
      const vips = Number($('cfgVips')?.value) || 0;
      const timeout = Number($('cfgTimeout').value) || 3;
      const deadlock = !!$('cfgDeadlock').checked;
      setBusy(true, `FIRING ${clients} WORKERS...`);
      showTerminalOutput(`[SYNCGATE COCKPIT] Spawning ${clients} worker processes (${readers} Readers, ${vips} VIPs, Deadlock=${deadlock})...\n`);
      postApi('/api/client/run', { tickets, gate, clients, readers, vips, timeout, deadlock })
        .then(res => {
          showTerminalOutput(res.output || 'No output.');
          setBusy(false, `WORKERS FINISHED (Exit code: ${res.exit_code})`);
        })
        .catch(err => {
          showTerminalOutput(`Error: ${err.message}`);
          setBusy(false, 'READY');
        });
    });
  }
})();
