#!/usr/bin/perl
# Handles the Login button's form (and the Log out button). Always replies with a redirect
# back to the page the visitor was on. It only accepts POST, so a link cannot log anyone in or out.
use strict;
use warnings;
use utf8;
use FindBin;
use lib $FindBin::Bin;
use CGI;
use Auth qw(login_allowed_here check_password login_cookie logout_cookie);

my $q = CGI->new;

# Where to go afterwards. Only a script in this same folder is accepted (e.g. "index.cgi?region=1"),
# so this cannot be used to send someone to another website.
sub safe_target {
    my $r = shift // '';
    $r =~ s/[\r\n]//g;
    if ($r =~ m{^(?:[^?]*/)?([A-Za-z0-9_-]+\.cgi)(\?[A-Za-z0-9_=&%.+-]*)?$}) {
        my ($script, $query) = ($1, $2 // '');
        $query =~ s/(?:^|(?<=[?&]))login=[A-Za-z]*&?//g;     # drop an old login=failed
        $query =~ s/[?&]$//;
        return $script . $query;
    }
    return 'index.cgi';
}
sub redirect {
    my ($to, @headers) = @_;
    print "Status: 303 See Other\r\n", (map { "$_\r\n" } @headers), "Location: $to\r\n\r\n";
    exit;
}

my $back = safe_target(scalar $q->param('return'));

redirect($back) unless ($ENV{REQUEST_METHOD} // '') eq 'POST';

if (($q->param('action') // '') eq 'logout') {
    redirect($back, logout_cookie());
}

redirect($back) unless login_allowed_here();        # see the login settings in config.pm

my ($user, $pass) = (scalar $q->param('username'), scalar $q->param('password'));
if (check_password($user, $pass)) {
    redirect($back, login_cookie($user));
}

sleep 1;                                                  # slows down password guessing
redirect($back . ($back =~ /\?/ ? '&' : '?') . 'login=failed');
