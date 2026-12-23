/* Hide/Show buttons for the shaded rows of a table: each button with
   class 'rowtoggle' hides or shows the rows of the tables in
   .table-container that have the class named in its data-rows (e.g.
   'away' for wines not at home, 'drunk' for wines all drunk); data-what
   says what they are, for its label. The rows are hidden to begin with,
   and the choice is remembered (under data-key), so it carries over to
   the next page with the same kind of rows. A button starts hidden, in
   case scripts are off, and is shown here. */
(function () {
    'use strict';

    var tables = document.querySelectorAll('.table-container table');

    /* Sets up one button. */
    function setUp(button) {
        var rows = button.getAttribute('data-rows');
        var what = button.getAttribute('data-what');
        var key  = button.getAttribute('data-key');

        /* Hides the rows if hide is true, otherwise shows them. */
        function apply(hide) {
            Array.prototype.forEach.call(tables, function (table) {
                table.classList.toggle('hide-' + rows, hide);
            });
            button.textContent = (hide ? 'Show ' : 'Hide ') + what;
            button.setAttribute('aria-pressed', hide ? 'true' : 'false');
            try { localStorage.setItem(key, hide ? '1' : '0'); }
            catch (e) { /* private browsing: just don't remember it */ }
        }

        var hide = true;
        try { hide = localStorage.getItem(key) !== '0'; } catch (e) { }

        button.addEventListener('click', function () {
            apply(button.getAttribute('aria-pressed') !== 'true');
        });
        apply(hide);
        button.hidden = false;
    }

    Array.prototype.forEach.call(
        document.querySelectorAll('button.rowtoggle'), setUp);
})();
