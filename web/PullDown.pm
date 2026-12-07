package PullDown;
# A general-purpose pull-down in the same style as StateButton: one big button showing the
# current choice; clicking it opens a list. Use it for any property with more than a few
# values, e.g. type of wine (red, white, port ...), style, or region (grouped by country).
# Needs /css/pulldown.css on the page.
#
#   pull_down(
#       name     => 'type',                       # form field name (letters, digits, - and _)
#       label    => 'Wine type',                  # small caption on the button, and the label if JavaScript is off
#       neutral  => 'Any type',                   # the "no filter" choice
#       options  => [                             # [ value, label, optional caption ]
#           ['red',   'Red'],
#           ['white', 'White'],
#           ['port',  'Port', '3 wines'],
#       ],
#       selected => $value,                       # current value, or undef/'' for neutral
#       colour   => 'rose',                       # colour once a choice is made (default red)
#       position => 'first',                      # 'first' / 'middle' / 'last' for a row of buttons
#   );
#
# Groups: an entry in "options" can be a group instead of a single option, e.g. regions
# listed under their country:
#
#       options => [ { group => 'France', options => [ ['bordeaux', 'Bordeaux', '12 wines'],
#                                                       ['rhone',    'Rhône'] ] },
#                    { group => 'Italy',  options => [ ['tuscany',  'Tuscany'] ] } ],
#
#   pull_down_valid(\@options, $value)   true if $value is one of the options (groups included)
#
# Options from a database, on the fly:
#
#   my @OPTS = pull_down_options_from_db($dbh, $sql, %settings);
#
#   The order of the list is the order of your ORDER BY, and the ORDER BY column does not have
#   to be shown. Name the columns you want used and add any others you like:
#
#       SELECT region AS label, id AS value, COUNT(*) AS note   -- what is shown
#       FROM ... GROUP BY ... ORDER BY sort_order, region        -- sort_order is NOT selected, or is
#                                                                -- selected but ignored
#
#   Columns are found by name: value, label, caption (or note), and group. If the query has no
#   column called "value" they are read by position instead: [group,] value, label [, caption].
#   Settings (all optional):
#     group => 1             a "group" column holds the group heading (order by it first!)
#     label => \%map | sub   change the label, e.g. { rose => 'Rosé' } or sub { ucfirst shift }
#     note  => sub           turn the caption into text, e.g. sub { "$_[0] wines" }
#     bind  => [ ... ]       values for any ? placeholders in the query
#
#   Do not put the result through a hash (%h = map {...}): a hash forgets the order. Keep it
#   as the list of [value, label] pairs this function returns.
#
# Side by side: "position" works exactly as it does in StateButton, and the two can share a
# row (use 'first' on whichever comes first and 'last' on whichever comes last). Load both
# stylesheets if you mix them.
#
# How it works: the page contains an ordinary <select> (so the form still works with no
# JavaScript). The script hides it and builds the button and list in its place; the select
# is what gets submitted. Keyboard: Up/Down/Home/End move, Enter or Space chooses, Escape
# closes, and typing jumps to a matching option. The JavaScript is written once per page.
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


our @EXPORT_OK = qw(pull_down pull_down_valid pull_down_options_from_db);

my %COLOUR = map { $_ => 1 } qw(gold green red rose tawny);
my $js_written;

sub _flatten { map { ref $_ eq 'HASH' ? @{ $_->{options} } : $_ } @{ $_[0] } }

sub pull_down_valid {
    my ($options, $value) = @_;
    return 0 unless defined $value && length $value;
    return (grep { $_->[0] eq $value } _flatten($options)) ? 1 : 0;
}

sub pull_down_options_from_db {
    my ($dbh, $sql, %o) = @_;
    my $sth = $dbh->prepare($sql);
    $sth->execute(@{ $o{bind} // [] });
    my @cols = @{ $sth->{NAME_lc} };
    my $rows = $sth->fetchall_arrayref;              # array of rows, in the order the database returned them

    # Named columns: if the query has a column called "value", columns are found by NAME, so
    # you can add any other column (e.g. a sort key) and it is simply ignored. Otherwise the
    # columns are read by position: [group,] value, label [, caption].
    my %at;
    if (grep { $_ eq 'value' } @cols) { @at{@cols} = 0 .. $#cols }
    else {
        my @names = ($o{group} ? 'group' : (), qw(value label note));
        @at{@names} = 0 .. $#names;
    }
    $at{note} = $at{caption} if !defined $at{note} && defined $at{caption};
    my $get = sub { my ($row, $k) = @_; defined $at{$k} ? $row->[ $at{$k} ] : undef };

    my $fix  = ref $o{label} eq 'HASH' ? sub { $o{label}{ $_[0] } // $_[0] }
             : ref $o{label} eq 'CODE' ? $o{label}
             :                           sub { $_[0] };

    # Only arrays are used from here on (never a hash keyed by value), so the order is exactly
    # the ORDER BY order.
    my (@out, $group, $current);
    for my $row (@$rows) {
        my ($g, $value, $label, $note) = map { $get->($row, $_) } qw(group value label note);
        my @opt = ($value, $fix->($label // $value));
        push @opt, ref $o{note} eq 'CODE' ? $o{note}->($note) : $note if defined $note;
        if ($o{group}) {
            if (!defined $current || $current ne $g) {
                $group = { group => $g, options => [] };
                push @out, $group;
                $current = $g;
            }
            push @{ $group->{options} }, \@opt;
        } else {
            push @out, \@opt;
        }
    }
    return wantarray ? @out : \@out;
}

sub _option_html {
    my ($o, $sel) = @_;
    my ($val, $text, $note) = @$o;
    return '  <option value="' . h($val) . '" data-note="' . h($note // '') . '"'
         . ($sel eq $val ? ' selected' : '') . '>' . h($text) . "</option>\n";
}

sub pull_down {
    my %o      = @_;
    my $name   = $o{name}    or die 'pull_down: "name" is required';
    my $opts   = $o{options} or die 'pull_down: "options" is required';
    die "pull_down: bad name '$name'" unless $name =~ /^[A-Za-z][\w-]*$/;

    my $label   = $o{label}   // $name;
    my $neutral = $o{neutral} // 'Any';
    my $sel     = $o{selected} // '';
    my $colour  = $COLOUR{ $o{colour} // '' } ? $o{colour} : 'red';
    my $pos     = $o{position} // '';
    die "pull_down: position must be 'first', 'middle' or 'last' (or left out)"
        if length $pos && $pos !~ /^(?:first|middle|last)$/;

    print qq{<div class="sb-row">\n} if $pos eq 'first';
    print qq{<div class="pd" data-pd data-colour="$colour">\n},
          qq{<label class="pd-label" for="$name">}, h($label), qq{</label>\n},
          qq{<select class="pd-select" id="$name" name="$name">\n},
          '  <option value="" data-note=""', ($sel eq '' ? ' selected' : ''), '>', h($neutral), "</option>\n";
    for my $item (@$opts) {
        if (ref $item eq 'HASH') {
            print '<optgroup label="', h($item->{group}), qq{">\n};
            print _option_html($_, $sel) for @{ $item->{options} };
            print "</optgroup>\n";
        } else {
            print _option_html($item, $sel);
        }
    }
    print "</select>\n</div>\n";
    print "</div>\n" if $pos eq 'last';           # closes the sb-row

    return if $js_written++;
    print <<'JS';
<script>
document.addEventListener('DOMContentLoaded', function () {
  var closers = [];
  function closeOthers(except) { closers.forEach(function (c) { if (c.box !== except) c.close(); }); }
  document.addEventListener('click', function (e) {
    closers.forEach(function (c) { if (!c.box.contains(e.target)) c.close(); });
  });

  document.querySelectorAll('[data-pd]').forEach(function (box, n) {
    var sel = box.querySelector('select');
    var label = box.querySelector('.pd-label').textContent;
    var id = 'pd' + n;
    var btn = document.createElement('button');
    btn.type = 'button';
    btn.className = 'pd-btn';
    btn.setAttribute('role', 'combobox');
    btn.setAttribute('aria-haspopup', 'listbox');
    btn.setAttribute('aria-expanded', 'false');
    btn.setAttribute('aria-controls', id + '-list');
    btn.innerHTML = '<span class="pd-text"><span class="pd-t"></span><span class="pd-s"></span></span><span class="pd-chev" aria-hidden="true"></span>';
    var title = btn.querySelector('.pd-t'), cap = btn.querySelector('.pd-s');

    var list = document.createElement('ul');
    list.className = 'pd-list';
    list.id = id + '-list';
    list.hidden = true;
    list.setAttribute('role', 'listbox');
    list.setAttribute('aria-label', label);

    var items = [];                                   // one <li> per <option>, in the same order
    function addOption(o) {
      var li = document.createElement('li');
      li.className = 'pd-opt';
      li.id = id + '-o' + o.index;
      li.dataset.i = o.index;
      li.setAttribute('role', 'option');
      li.innerHTML = '<span class="pd-ot"></span><span class="pd-on"></span>';
      li.firstChild.textContent = o.text;
      li.lastChild.textContent = o.dataset.note || '';
      list.appendChild(li);
      items[o.index] = li;
    }
    Array.prototype.forEach.call(sel.children, function (c) {
      if (c.tagName === 'OPTGROUP') {
        var g = document.createElement('li');
        g.className = 'pd-group';
        g.setAttribute('role', 'presentation');
        g.textContent = c.label;
        list.appendChild(g);
        Array.prototype.forEach.call(c.children, addOption);
      } else {
        addOption(c);
      }
    });

    var active = sel.selectedIndex, typed = '', typedTimer;

    function show() {                                 // make the button look like the select's current option
      var o = sel.options[sel.selectedIndex];
      btn.dataset.state = o.value ? 'active' : 'neutral';
      title.textContent = o.text;
      cap.textContent = label;
      btn.setAttribute('aria-label', label + ': ' + o.text);
      items.forEach(function (li, i) { li.setAttribute('aria-selected', i === sel.selectedIndex ? 'true' : 'false'); });
    }
    function setActive(i) {
      if (i < 0 || i >= items.length) return;
      if (items[active]) items[active].classList.remove('pd-active');
      active = i;
      var li = items[i];
      li.classList.add('pd-active');
      btn.setAttribute('aria-activedescendant', li.id);
      if (li.offsetTop < list.scrollTop) list.scrollTop = li.offsetTop - 40;     // keep it in view
      else if (li.offsetTop + li.offsetHeight > list.scrollTop + list.clientHeight)
        list.scrollTop = li.offsetTop + li.offsetHeight - list.clientHeight + 6;
    }
    function open() {
      closeOthers(box);
      list.hidden = false;
      btn.setAttribute('aria-expanded', 'true');
      setActive(sel.selectedIndex);
    }
    function close() {
      list.hidden = true;
      btn.setAttribute('aria-expanded', 'false');
      btn.removeAttribute('aria-activedescendant');
    }
    function choose(i) { sel.selectedIndex = i; show(); close(); btn.focus(); }

    btn.addEventListener('click', function (e) {
      if (e.detail === 0) return;                     // keyboard "clicks" are handled in keydown
      if (list.hidden) open(); else close();
    });
    list.addEventListener('mousedown', function (e) { e.preventDefault(); });   // keep focus on the button
    list.addEventListener('click', function (e) {
      var li = e.target.closest('.pd-opt');
      if (li) choose(+li.dataset.i);
    });
    list.addEventListener('mouseover', function (e) {
      var li = e.target.closest('.pd-opt');
      if (li) setActive(+li.dataset.i);
    });
    btn.addEventListener('keydown', function (e) {
      var k = e.key, isOpen = !list.hidden;
      if (k === 'ArrowDown' || k === 'ArrowUp') {
        e.preventDefault();
        if (!isOpen) open(); else setActive(Math.max(0, Math.min(items.length - 1, active + (k === 'ArrowDown' ? 1 : -1))));
      } else if (k === 'Home' && isOpen) { e.preventDefault(); setActive(0); }
      else if (k === 'End' && isOpen)    { e.preventDefault(); setActive(items.length - 1); }
      else if (k === 'Escape' && isOpen) { e.preventDefault(); close(); }
      else if (k === 'Tab' && isOpen)    { close(); }
      else if ((k === 'Enter' || k === ' ') && !(k === ' ' && typed)) {
        e.preventDefault();
        if (isOpen) choose(active); else open();
      } else if (k.length === 1 && !e.ctrlKey && !e.metaKey && !e.altKey) {   // type-ahead
        typed += k.toLowerCase();
        clearTimeout(typedTimer);
        typedTimer = setTimeout(function () { typed = ''; }, 700);
        for (var i = 0; i < sel.options.length; i++) {
          if (sel.options[i].text.toLowerCase().indexOf(typed) === 0) {
            if (isOpen) setActive(i); else { sel.selectedIndex = i; show(); }
            break;
          }
        }
      }
    });

    closers.push({ box: box, close: close });
    sel.hidden = true;                                // still submitted with the form, just not shown
    box.querySelector('.pd-label').hidden = true;
    box.appendChild(btn);
    box.appendChild(list);
    show();
  });
});
</script>
JS
}

1;
