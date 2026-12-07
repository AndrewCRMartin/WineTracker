package StatusButton;
# The "status" filter. The button itself is the general-purpose StateButton;
# this module supplies what is specific to readiness: the three states and their SQL.
#
#     At Home
#     In Bond
#     In Tax-paid Storage
#
#   StatusControl(selected => $state, position => 'first')
#                                             prints the button (and its JavaScript);
#                                             position is optional, see StateButton.pm
#   status_state_condition($state, $year)      ->  ($sql_condition, @bind_values)
#   status_state_valid($string)                ->  true if it is one of the three states
#
# Needs /css/statebutton.css on the page.
use strict;
use warnings;
use utf8;
use Exporter 'import';
use ThreeStateButton qw(state_button state_button_valid);

our @EXPORT_OK = qw(StatusControl status_state_condition status_state_valid);

# A wine is "drink up" when its window closes within this many years after the current year.
our $DRINK_UP_YEARS = 0;

# value (used in the URL), label, small caption
my @STATES = (
    ['in-bond',    'In Bond', 'Professional Storage', 'green'],
    ['tp-stored',  'Tax paid','Professional Storage', 'red'  ],
    ['any-status', 'Any status', '',                  'gold' ],
);

sub status_state_valid { return state_button_valid(\@STATES, shift) }

# The SQL is fixed text chosen from this table; the year travels as a ? placeholder.
sub status_state_condition {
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

sub StatusControl {
    my %o = @_;

    $o{'selected'} = 'at-home' if(!defined($o{'selected'}) ||
                                  ($o{'selected'} eq ''));
    
    state_button(
        name     => 'status',
        label    => 'Status',
        neutral  => ['At Home', 'Tax Paid and Delivered'],
        states   => \@STATES,
        selected => $o{selected},
        position => $o{position},          # 'first' / 'middle' / 'last' when side by side
    );
}

1;
