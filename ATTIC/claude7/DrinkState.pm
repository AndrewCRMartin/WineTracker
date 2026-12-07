package DrinkState;
# The "drinking readiness" filter. The button itself is the general-purpose StateButton;
# this module supplies what is specific to readiness: the three states and their SQL.
#
#     Not ready   the window has not opened yet
#     Ready       inside the window, with time to spare
#     Drink up    inside the window, but it closes this year or next
#
#   drink_state_control(selected => $state, position => 'first')
#                                             prints the button (and its JavaScript);
#                                             position is optional, see StateButton.pm
#   drink_state_condition($state, $year)      ->  ($sql_condition, @bind_values)
#   drink_state_valid($string)                ->  true if it is one of the three states
#
# Needs /css/statebutton.css on the page.
use strict;
use warnings;
use utf8;
use Exporter 'import';
use StateButton qw(state_button state_button_valid);

our @EXPORT_OK = qw(drink_state_control drink_state_condition drink_state_valid);

# A wine is "drink up" when its window closes within this many years after the current year.
our $DRINK_UP_YEARS = 1;

# value (used in the URL), label, small caption
my @STATES = (
    ['not-ready', 'Not ready', 'Needs more time', 'gold' ],
    ['ready',     'Ready',     'In its window',   'green'],
    ['drink-up',  'Drink up',  'Finishing soon',  'red'  ],
);

sub drink_state_valid { return state_button_valid(\@STATES, shift) }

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

sub drink_state_control {
    my %o = @_;
    state_button(
        name     => $o{name} // 'readiness',
        label    => 'Drinking readiness',
        neutral  => ['Any readiness', 'Any wine'],
        states   => \@STATES,
        selected => $o{selected},
        position => $o{position},          # 'first' / 'middle' / 'last' when side by side
    );
}

1;
