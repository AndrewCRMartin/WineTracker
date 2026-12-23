/* Draws the charts on a page with D3 (d3.min.js, loaded first): every
   .pie and .hist element, from the figures in its data-chart (written
   by Charts.pm). Colours come from wine.css (--s1 ... --s7, --s-other
   and the wine colours). Used by the Statistics and In-bond pages. */
(function () {
  if (!window.d3) {                                   // D3 could not be loaded: the tables still work
    document.querySelectorAll('.pie, .hist').forEach(function (el) {
      el.textContent = 'The chart could not be drawn (D3 did not load). The figures are below.';
      el.className += ' failed';
    });
    return;
  }
  var tip = d3.select('body').append('div').attr('class', 'chart-tip').attr('role', 'tooltip');
  function showTip(event, html) {
    tip.html(html).style('opacity', 1)
       .style('left', (event.pageX + 14) + 'px').style('top', (event.pageY - 12) + 'px');
  }
  function hideTip() { tip.style('opacity', 0); }
  function money(v) { return '\u00a3' + d3.format(',.0f')(v); }
  function amount(v, unit) {
    if (unit === 'money') return money(v);
    return v + ' ' + (v === 1 ? (unit === 'wines' ? 'wine' : 'bottle') : unit);
  }
  function esc(s) { return String(s).replace(/[&<>"]/g, function (c) { return '&#' + c.charCodeAt(0) + ';'; }); }

  // ---- pie charts
  d3.selectAll('.pie').each(function () {
    var el = this, data = JSON.parse(el.dataset.chart), unit = el.dataset.unit;
    var total = d3.sum(data, function (d) { return d.value; });
    var size = 240, r = size / 2 - 4;
    var svg = d3.select(el).append('svg')
        .attr('viewBox', [-size / 2, -size / 2, size, size].join(' '))
        .attr('role', 'img')
        .attr('aria-label', el.parentNode.querySelector('figcaption .v').textContent + ' (figures in the table below)');
    svg.append('circle').attr('class', 'pie-edge').attr('r', r);   // so pale slices have an edge
    var arcs = d3.pie().sort(null).value(function (d) { return d.value; })(data.filter(function (d) { return d.value > 0; }));
    svg.selectAll('path').data(arcs).join('path')
        .attr('d', d3.arc().innerRadius(0).outerRadius(r))
        .attr('class', function (d) { return 'slice s-' + d.data.slot; })
        .on('mousemove', function (event, d) {
          showTip(event, '<b>' + esc(d.data.label) + '</b><br>' + amount(d.data.value, unit) +
                         ' (' + d3.format('.0%')(d.data.value / total) + ')');
        })
        .on('mouseleave', hideTip);
    svg.select('.pie-edge').raise();
  });

  // ---- histograms
  d3.selectAll('.hist').each(function () {
    var el = this, data = JSON.parse(el.dataset.chart), band = +el.dataset.band, max = +el.dataset.max;
    var W = 440, H = 220, m = { top: 10, right: 6, bottom: 28, left: 34 };
    var x = d3.scaleBand().domain(data.map(function (d) { return d.from; }))
              .range([m.left, W - m.right]).paddingInner(0).paddingOuter(0);
    var y = d3.scaleLinear().domain([0, max || 1]).nice().range([H - m.bottom, m.top]);
    var svg = d3.select(el).append('svg').attr('viewBox', '0 0 ' + W + ' ' + H)
        .attr('role', 'img')
        .attr('aria-label', el.parentNode.querySelector('figcaption .v').textContent + ': bottles by price band (table below)');

    svg.append('g').attr('class', 'grid').attr('transform', 'translate(' + m.left + ',0)')
       .call(d3.axisLeft(y).ticks(5).tickSize(-(W - m.left - m.right)).tickFormat(''))
       .call(function (g) { g.select('.domain').remove(); });
    svg.append('g').attr('class', 'axis').attr('transform', 'translate(' + m.left + ',0)')
       .call(d3.axisLeft(y).ticks(5).tickSizeOuter(0))
       .call(function (g) { g.select('.domain').remove(); });
    svg.append('g').attr('class', 'axis').attr('transform', 'translate(0,' + (H - m.bottom) + ')')
       .call(d3.axisBottom(d3.scaleLinear().domain([0, data.length * band]).range([m.left, W - m.right]))
               .tickValues(d3.range(0, data.length * band + 1, band * 2))
               .tickFormat(function (v) { return '\u00a3' + v; }).tickSizeOuter(0));

    var gap = 2, rad = 4;
    svg.append('g').selectAll('path').data(data.filter(function (d) { return d.value > 0; })).join('path')
        .attr('class', 'bar')
        .attr('d', function (d) {                     // rounded top corners, square at the baseline
          var x0 = x(d.from) + gap / 2, w = Math.max(1, x.bandwidth() - gap), y0 = y(d.value), b = y(0);
          var k = Math.min(rad, w / 2, b - y0);
          return 'M' + x0 + ',' + b + 'V' + (y0 + k) + 'Q' + x0 + ',' + y0 + ' ' + (x0 + k) + ',' + y0 +
                 'H' + (x0 + w - k) + 'Q' + (x0 + w) + ',' + y0 + ' ' + (x0 + w) + ',' + (y0 + k) + 'V' + b + 'Z';
        });
    // Hover targets: the whole height of each band, so short bars are easy to point at
    svg.append('g').selectAll('rect').data(data).join('rect')
        .attr('class', 'hit').attr('x', function (d) { return x(d.from); }).attr('width', x.bandwidth())
        .attr('y', m.top).attr('height', H - m.bottom - m.top)
        .on('mousemove', function (event, d) {
          showTip(event, '<b>\u00a3' + d.from + '\u2013\u00a3' + (d.from + band - 0.01).toFixed(2) + '</b><br>' +
                         amount(d.value, 'bottles'));
        })
        .on('mouseleave', hideTip);
  });
})();
