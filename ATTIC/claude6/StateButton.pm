package StateButton;
# A general-purpose "state button": ONE big button that cycles through a neutral state
# (no filter) and then each of your states, one click at a time:
#
#     neutral  ->  state 1  ->  state 2  ->  state 3  ->  (back to neutral)
#
# Use it for any property that has three sensible values, e.g. readiness, stock level,
# wine style. Needs /css/statebutton.css on the page.
#
#   state_button(
#       name     => 'readiness',                       # form field name (letters, digits, - and _)
#       label    => 'Drinking readiness',              # heading, also the label if JavaScript is off
#       neutral  => ['Any readiness', 'Any wine'],     # the 4th state: [label, small caption]
#       states   => [                                  # in click order: [value, label, caption, colour]
#           ['not-ready', 'Not ready', 'Needs more time', 'gold' ],
#           ['ready',     'Ready',     'In its window',   'green'],
#           ['drink-up',  'Drink up',  'Finishing soon',  'red'  ],
#       ],
#       selected => $value,                            # current value, or undef/'' for neutral
#       pips     => 1,                                 # 1 = show the progress dots, 0 = hide them
#   );
#   state_button_valid(\@states, $value)               # true if $value is one of the states
#
# Colours: gold, green, red, rose, tawny (add more in statebutton.css).
#
# How it works: the page contains an ordinary <select> (so the form still works with no
# JavaScript). The script hides it and puts the button in its place; each click moves the
# select to its next option, and the select is what gets submitted. The JavaScript is
# written once per page, however many buttons there are.
use strict;
use warnings;
use utf8;
use Exporter 'import';
use WineShop qw(h);

our @EXPORT_OK = qw(state_button state_button_valid);

my %COLOUR = map { $_ => 1 } qw(gold green red rose tawny);
my $js_written;

sub state_button_valid {
    my ($states, $value) = @_;
    return 0 unless defined $value && length $value;
    return (grep { $_->[0] eq $value } @$states) ? 1 : 0;
}

sub state_button {
    my %o      = @_;
    my $name   = $o{name}   or die 'state_button: "name" is required';
    my $states = $o{states} or die 'state_button: "states" is required';
    die "state_button: bad name '$name'" unless $name =~ /^[A-Za-z][\w-]*$/;

    my $label = $o{label} // $name;
    my ($nlabel, $nnote) = @{ $o{neutral} // ['Any', 'No filter'] };
    my $sel   = $o{selected} // '';
    my $pips  = $o{pips} // 1 ? 1 : 0;

    print qq{<div class="sb" data-sb data-pips="$pips">\n},
          qq{<label class="sb-label" for="$name">}, h($label), qq{</label>\n},
          qq{<select class="sb-select" id="$name" name="$name">\n},
          qq{  <option value="" data-note="}, h($nnote), '"', ($sel eq '' ? ' selected' : ''), '>', h($nlabel), "</option>\n";
    for my $s (@$states) {
        my ($val, $text, $note, $colour) = @$s;
        $colour = 'gold' unless $COLOUR{ $colour // '' };
        print qq{  <option value="}, h($val), qq{" data-note="}, h($note // ''), qq{" data-colour="$colour"},
              ($sel eq $val ? ' selected' : ''), '>', h($text), "</option>\n";
    }
    print "</select>\n</div>\n";

    return if $js_written++;
    print <<'JS';
<script>
document.addEventListener('DOMContentLoaded', function () {
  document.querySelectorAll('[data-sb]').forEach(function (box) {
    var sel = box.querySelector('select');
    var pipCount = box.dataset.pips === '1' ? sel.options.length - 1 : 0;
    var btn = document.createElement('button');
    btn.type = 'button';
    btn.className = 'sb-btn';
    btn.innerHTML = '<span class="sb-text"><span class="sb-t" aria-live="polite"></span><span class="sb-s"></span></span>';
    var pips = document.createElement('span');
    pips.className = 'sb-pips';
    pips.setAttribute('aria-hidden', 'true');
    for (var i = 0; i < pipCount; i++) pips.appendChild(document.createElement('i'));
    if (pipCount) btn.appendChild(pips);
    var title = btn.querySelector('.sb-t'), note = btn.querySelector('.sb-s');
    var label = box.querySelector('.sb-label').textContent;

    var hint = document.createElement('span');
    hint.className = 'sb-hint';
    hint.textContent = 'Click to cycle: ' + Array.prototype.map.call(sel.options, function (o) {
      return o.text.toLowerCase();
    }).join(', ');

    function show() {                           // make the button look like the select's current option
      var o = sel.options[sel.selectedIndex];
      btn.dataset.state = sel.selectedIndex === 0 ? 'neutral' : 'active';
      btn.dataset.colour = o.dataset.colour || '';
      title.textContent = o.text;
      note.textContent = o.dataset.note || '';
      Array.prototype.forEach.call(pips.children, function (p, n) {
        p.className = n < sel.selectedIndex ? 'on' : '';
      });
      btn.setAttribute('aria-label', label + ': ' + o.text + '. Click to change.');
    }
    btn.addEventListener('click', function () {
      sel.selectedIndex = (sel.selectedIndex + 1) % sel.options.length;   // next state, wrapping round
      show();
    });

    sel.hidden = true;                          // still submitted with the form, just not shown
    box.querySelector('.sb-label').hidden = true;
    box.appendChild(btn);
    box.appendChild(hint);
    show();
  });
});
</script>
JS
}

1;
