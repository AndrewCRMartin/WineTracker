package DrinkState;
# The single three-state "drinking readiness" button for the Fine-tune panel.
# Each click moves it on to the next state:
#
#     Any readiness  ->  Not ready  ->  Ready  ->  Drink up  ->  (back to Any)
#
#     Not ready   the window has not opened yet
#     Ready       inside the window, with time to spare
#     Drink up    inside the window, but it closes this year or next
#
# Needs /css/drinkstate.css on the page.
#
#   drink_state_control(selected => $state, name => 'readiness')
#         prints the control, plus the JavaScript it needs (once per page)
#   drink_state_condition($state, $year)  ->  ($sql_condition, @bind_values)
#   drink_state_valid($string)            ->  true if it is one of the three states
#
# How it works: the page contains an ordinary <select> (so the form works even with no
# JavaScript). The script hides it and puts a big button in its place; each click on the
# button moves the select to its next option, and the select is what gets submitted.
use strict;
use warnings;
use utf8;
use Exporter 'import';
use WineShop qw(h);

our @EXPORT_OK = qw(drink_state_control drink_state_condition drink_state_valid);

# A wine is "drink up" when its window closes within this many years after the current year.
our $DRINK_UP_YEARS = 1;

# value (used in the URL), label, small caption
my @STATES = (
    ['not-ready', 'Not ready', 'Needs more time'],
    ['ready',     'Ready',     'In its window'],
    ['drink-up',  'Drink up',  'Finishing soon'],
);
my %IS_STATE = map { $_->[0] => 1 } @STATES;

sub drink_state_valid { my $v = shift; return defined $v && $IS_STATE{$v} ? 1 : 0 }

# The SQL is fixed text chosen from this table; the year travels as a ? placeholder.
sub drink_state_condition {
    my ($state, $year) = @_;
    my $last = $year + $DRINK_UP_YEARS;
    return ('w.drink_from > ?', $year)
        if $state eq 'not-ready';
    return ('w.drink_from <= ? AND w.drink_to > ?', $year, $last)
        if $state eq 'ready';
    return ('w.drink_from <= ? AND w.drink_to >= ? AND w.drink_to <= ?', $year, $year, $last)
        if $state eq 'drink-up';
    die "unknown drink state '$state'";
}

my $js_written;

sub drink_state_control {
    my %o    = @_;
    my $name = $o{name} // 'readiness';
    my $sel  = $o{selected} // '';

    print qq{<div class="ds" data-ds>\n<label class="ds-label" for="}, h($name), qq{">Drinking readiness</label>\n},
          qq{<select class="ds-select" id="}, h($name), qq{" name="}, h($name), qq{">\n},
          qq{  <option value="" data-note="Any wine"}, ($sel eq '' ? ' selected' : ''), qq{>Any readiness</option>\n};
    for my $s (@STATES) {
        my ($val, $label, $note) = @$s;
        print qq{  <option value="$val" data-note="}, h($note), '"', ($sel eq $val ? ' selected' : ''),
              '>', h($label), "</option>\n";
    }
    print "</select>\n</div>\n";

    return if $js_written++;          # the script goes out once, however many controls there are
    print <<'JS';
<script>
document.addEventListener('DOMContentLoaded', function () {
  document.querySelectorAll('[data-ds]').forEach(function (box) {
    var sel = box.querySelector('select');
    var btn = document.createElement('button');
    btn.type = 'button';
    btn.className = 'ds-btn';
    btn.innerHTML = '<span class="ds-text"><span class="ds-t" aria-live="polite"></span><span class="ds-s"></span></span>' +
                    '<span class="ds-pips" aria-hidden="true"><i></i><i></i><i></i></span>';
    var title = btn.querySelector('.ds-t'), note = btn.querySelector('.ds-s');
    var hint = document.createElement('span');
    hint.className = 'ds-hint';
    hint.textContent = 'Click to cycle: any, not ready, ready, drink up';

    function show() {                           // make the button look like the select's current option
      var o = sel.options[sel.selectedIndex];
      btn.dataset.state = o.value || 'any';
      title.textContent = o.text;
      note.textContent = o.dataset.note || '';
      btn.setAttribute('aria-label', 'Drinking readiness: ' + o.text + '. Click to change.');
    }
    btn.addEventListener('click', function () {
      sel.selectedIndex = (sel.selectedIndex + 1) % sel.options.length;   // next state, wrapping round
      show();
    });

    sel.hidden = true;                          // still submitted with the form, just not shown
    box.querySelector('.ds-label').hidden = true;
    box.appendChild(btn);
    box.appendChild(hint);
    show();
  });
});
</script>
JS
}

1;
