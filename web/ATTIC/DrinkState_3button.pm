package DrinkState;
# The three-state "drinking readiness" control for the Fine-tune panel:
#
#     Not ready   -> the window has not opened yet
#     Ready       -> inside the window, with time to spare
#     Drink up    -> inside the window, but it closes this year or next
#
# Nothing selected means "any". Needs /css/drinkstate.css on the page.
#
#   drink_state_control(selected => $state, name => 'readiness')
#         prints the control, plus the JavaScript it needs (once per page)
#   drink_state_condition($state, $year)  ->  ($sql_condition, @bind_values)
#   drink_state_valid($string)            ->  true if it is one of the three states
use strict;
use warnings;
use utf8;
use Exporter 'import';

# Escape anything that came from the database (or the URL) before it goes into HTML.
sub h {
    my $s = shift // '';
    $s =~ s/&/&amp;/g;  $s =~ s/</&lt;/g;  $s =~ s/>/&gt;/g;
    $s =~ s/"/&quot;/g; $s =~ s/'/&#39;/g;
    return $s;
}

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
    my $sel  = $o{selected};

    print qq{<fieldset class="ds" data-ds>\n<legend>Drinking readiness</legend>\n<div class="ds-row">\n};
    for my $s (@STATES) {
        my ($val, $label, $note) = @$s;
        my $checked = (defined $sel && $sel eq $val) ? ' checked' : '';
        print qq{  <label class="ds-opt ds-$val"><input type="radio" name="}, h($name),
              qq{" value="$val"$checked><span class="ds-face"><span class="ds-t">}, h($label),
              qq{</span><span class="ds-s">}, h($note), qq{</span></span></label>\n};
    }
    print "</div>\n</fieldset>\n";

    # The JavaScript lets you click the selected option again (or press "Any") to clear it,
    # because a plain radio group cannot be un-selected. Without JavaScript the control
    # still works; "Clear all filters" resets it.
    return if $js_written++;
    print <<'JS';
<script>
document.addEventListener('DOMContentLoaded', function () {
  document.querySelectorAll('[data-ds]').forEach(function (fs) {
    var radios = fs.querySelectorAll('input[type=radio]');
    var any = document.createElement('button');
    any.type = 'button';
    any.className = 'ds-clear';
    any.textContent = 'Any readiness';
    fs.appendChild(any);

    function sync() {                       // remember which radio was checked before the next click
      radios.forEach(function (r) { r.dataset.was = r.checked ? '1' : '0'; });
      any.hidden = !fs.querySelector('input:checked');
    }
    fs.addEventListener('click', function (e) {
      var r = e.target;
      if (r.type === 'radio' && r.dataset.was === '1') r.checked = false;   // second click = unselect
      sync();
    });
    any.addEventListener('click', function () {
      radios.forEach(function (r) { r.checked = false; });
      sync();
    });
    sync();
  });
});
</script>
JS
}

1;
