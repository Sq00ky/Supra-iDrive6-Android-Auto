/* NBT-AAD site: behaviour only. Pages are pre-rendered by build.mjs. */
(() => {
  const $ = (sel, root = document) => root.querySelector(sel);
  const $$ = (sel, root = document) => [...root.querySelectorAll(sel)];
  const ROOT = document.documentElement.dataset.root || './';

  // Old single-page links (#/install, #/cars?q=F30) go to the real pages.
  const old = location.hash.match(/^#\/([a-z]+)(\?[^#]*)?$/);
  if (old) {
    const slug = old[1] === 'cars' ? 'compatibility' : old[1];
    location.replace(ROOT + slug + '/' + (old[2] || ''));
    return;
  }

  // Mobile menu
  const nav = $('#nav'), menu = $('#menu');
  if (menu) menu.addEventListener('click', () => {
    const open = nav.classList.toggle('open');
    menu.setAttribute('aria-expanded', String(open));
  });

  // Copy the coding values
  const copyText = (text, btn) => {
    const done = () => {
      const t = btn.textContent;
      btn.classList.add('done'); btn.textContent = 'Copied';
      setTimeout(() => { btn.classList.remove('done'); btn.textContent = t; }, 1400);
    };
    (navigator.clipboard && isSecureContext ? navigator.clipboard.writeText(text) : Promise.reject()).then(done, () => {
      const ta = document.createElement('textarea');
      ta.value = text; document.body.appendChild(ta); ta.select();
      try { document.execCommand('copy'); done(); } catch (e) {}
      ta.remove();
    });
  };
  $$('[data-copy]').forEach(b => b.addEventListener('click', () => copyText(b.dataset.text, b)));

  // Video: load YouTube only when asked
  $$('.yt').forEach(b => b.addEventListener('click', () => {
    const f = document.createElement('iframe');
    f.src = `https://www.youtube-nocookie.com/embed/${b.dataset.yt}?autoplay=1&rel=0`;
    f.title = 'iDrive 6 & Toyota Supra: Free Android Auto Install Guide';
    f.allow = 'autoplay; encrypted-media; picture-in-picture';
    f.allowFullscreen = true;
    b.replaceChildren(f);
  }, { once: true }));

  // Help: search the questions
  const fq = $('#faqq');
  if (fq) {
    const items = $$('.faq details');
    const run = () => {
      const words = fq.value.toLowerCase().split(/\s+/).filter(Boolean);
      let n = 0;
      items.forEach(d => { const hit = words.every(w => d.textContent.toLowerCase().includes(w)); d.hidden = !hit; if (hit) n++; });
      $$('.faq-g').forEach(g => { g.hidden = !g.querySelector('details:not([hidden])'); });
      $('#faqnone').hidden = n > 0;
      $('#faqn').textContent = words.length ? `${n} of ${items.length}` : `${items.length} questions`;
    };
    fq.addEventListener('input', run);
  }

  // Compatibility: search the confirmed cars
  const cq = $('#carq');
  if (cq) {
    const CARS = JSON.parse($('#cars-data').textContent);
    const hay = c => `${c.make} ${c.model} ${c.code} ${c.years} ${c.note || ''}`.toLowerCase();
    const find = q => {
      const w = q.trim().toLowerCase().split(/\s+/).filter(Boolean);
      return w.length ? CARS.filter(c => w.every(x => hay(c).includes(x))) : CARS;
    };
    const list = $('#carlist');
    const draw = () => {
      const hits = find(cq.value);
      list.innerHTML = hits.length
        ? hits.map(c => `<div class="row"><span class="code">${c.code}</span><span class="nm">${c.make} ${c.model}${c.note ? `<small>${c.note}</small>` : ''}</span><span class="yr">${c.years}</span></div>`).join('')
        : `<div class="none">Not confirmed yet. If your car has iDrive 6 (NBT Evo), it may still work. Try it and add your result.</div>`;
    };
    const q = new URLSearchParams(location.search).get('q');
    if (q) { cq.value = q; draw(); }
    cq.addEventListener('input', draw);
  }

  // Live GitHub star count
  const gh = $('#gh');
  if (gh) fetch('https://api.github.com/repos/Sq00ky/Supra-iDrive6-Android-Auto')
    .then(r => (r.ok ? r.json() : null))
    .then(d => {
      if (!d || !d.stargazers_count) return;
      const n = d.stargazers_count;
      $('span', gh).textContent = n.toLocaleString('en-US');
      gh.setAttribute('aria-label', `GitHub, ${n} stars`);
    })
    .catch(() => {});
})();
