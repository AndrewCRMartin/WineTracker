/* Sortable tables: clicking a column heading of a table in a
   .table-container sorts its rows by that column, and clicking it again
   reverses the order. Columns whose cells are all numbers (prices such
   as "£12.50" included, "-" counting as 0) sort as numbers; others sort
   as text, ignoring case, with numbers in the text in numeric order.
   Empty cells always go last. */
(function () {
    'use strict';

    /* The number in a cell's text, or NaN if it is not a number. */
    function numberOf(text) {
        var t = text.replace(/[£,\s]/g, '');
        if (t === '-') return 0;
        return /^-?\d+(\.\d+)?$/.test(t) ? parseFloat(t) : NaN;
    }

    /* Whether every non-empty cell in column col is a number. */
    function isNumeric(rows, col) {
        return rows.every(function (row) {
            var text = row.cells[col].textContent.trim();
            return text === '' || !isNaN(numberOf(text));
        });
    }

    /* Sorts table's rows by column col, ascending unless descending. */
    function sortRows(table, col, descending) {
        var body    = table.tBodies[0];
        var rows    = Array.prototype.slice.call(body.rows);
        var numeric = isNumeric(rows, col);
        var sign    = descending ? -1 : 1;
        var keyed   = rows.map(function (row, index) {
            var text = row.cells[col].textContent.trim();
            return { row: row, index: index, text: text,
                     num: numeric ? numberOf(text) : 0 };
        });

        keyed.sort(function (a, b) {
            if ((a.text === '') !== (b.text === ''))
                return a.text === '' ? 1 : -1;
            var order = numeric ? a.num - b.num
                : a.text.localeCompare(b.text, undefined,
                                       { numeric: true,
                                         sensitivity: 'base' });
            return order !== 0 ? sign * order : a.index - b.index;
        });
        keyed.forEach(function (k) { body.appendChild(k.row); });
    }

    /* Turns each heading of table into a button that sorts by it. */
    function makeSortable(table) {
        var headings = table.tHead ? table.tHead.rows[0].cells : [];

        Array.prototype.forEach.call(headings, function (th, col) {
            var button = document.createElement('button');
            button.type = 'button';
            button.className = 'sort';
            while (th.firstChild) button.appendChild(th.firstChild);
            th.appendChild(button);
            th.setAttribute('aria-sort', 'none');

            button.addEventListener('click', function () {
                var descending = th.getAttribute('aria-sort') === 'ascending';
                Array.prototype.forEach.call(headings, function (other) {
                    other.setAttribute('aria-sort', 'none');
                });
                sortRows(table, col, descending);
                th.setAttribute('aria-sort',
                                descending ? 'descending' : 'ascending');
            });
        });
    }

    Array.prototype.forEach.call(
        document.querySelectorAll('.table-container table'), makeSortable);
})();
