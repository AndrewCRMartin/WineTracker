#!/usr/bin/perl
# Records that one bottle of a wine has been removed, by adding one to its
# 'bottles' value in the 'drunk' table. Called by the 'Remove' button in wine.tt.
# Only wine at home ($config::homeStatus) can be removed, as only that can be drunk.
#
#    POST remove.cgi   id=<collectionid>
#
# Only for logged-in users (see Auth.pm).
#
# Replies with plain text: the number of bottles left, or an error message
# (with an HTTP error status).
use strict;
use FindBin qw( $RealBin );
use lib $RealBin;
use CGI;
use DBI;
use config;
use Auth qw(logged_in);

my $cgi = new CGI;

# Only accept requests from our own page: links and forms can't send this header
if(($cgi->request_method() ne 'POST') ||
   ($ENV{'HTTP_X_REQUESTED_WITH'} ne 'WineTracker'))
{
    Reply('405 Method Not Allowed', 'Please use the Remove button');
}

Reply('401 Unauthorized', 'Please log in again to remove bottles') if(!defined(logged_in()));

my $wineid = $cgi->param('id');
Reply('400 Bad Request', 'Bad wine ID') if($wineid !~ /^[0-9]{1,9}\z/);

my $dbh = DBI->connect($config::dbsource, '', '',
                       {AutoCommit => 1, RaiseError => 1, PrintError => 0});

my $left;
my $atHome;
my $ok = eval
{
    $dbh->begin_work;
    # One removal at a time, so two clicks can't both insert a row or take the last bottle
    $dbh->do('LOCK TABLE drunk IN SHARE ROW EXCLUSIVE MODE');

    ($left, $atHome) = BottlesLeft($dbh, $wineid);
    if(defined($left) && $atHome && ($left > 0))
    {
        my $nRows = $dbh->do('UPDATE drunk SET bottles = COALESCE(bottles, 0) + 1 WHERE collectionid = ?',
                             undef, $wineid);
        if($nRows == 0)         # Not in the table yet
        {
            $dbh->do('INSERT INTO drunk (collectionid, bottles) VALUES (?, 1)',
                     undef, $wineid);
        }
        $dbh->commit;
        $left--;
    }
    else
    {
        $dbh->rollback;
        $left = -1 if(defined($left));
    }
    1;
};

if(!$ok)
{
    warn "remove.cgi: $@";      # Details go to the web server's error log
    eval { $dbh->rollback; };
    Reply('500 Internal Server Error', 'Unable to update the database');
}
Reply('404 Not Found', 'Wine not found')    if(!defined($left));
Reply('403 Forbidden', "Only wine that is $config::homeStatus can be removed") if(!$atHome);
Reply('409 Conflict',  'No bottles left')   if($left < 0);
Reply('200 OK', $left);


# Returns the bottles left of a wine (undef if there is no such wine), and whether
# it is at home
sub BottlesLeft
{
    my($dbh, $wineid) = @_;
    my ($left, $atHome) = $dbh->selectrow_array(<<__EOF, undef, $config::homeStatus, $wineid);
SELECT c.bottles - COALESCE((SELECT SUM(d.bottles) FROM drunk d
                             WHERE d.collectionid = c.collectionid), 0),
       COALESCE(TRIM(s.name) = ?, FALSE)
FROM   collection c LEFT JOIN status s ON s.statusid = c.statusid
WHERE  c.collectionid = ?
__EOF
    return($left, $atHome);
}

sub Reply
{
    my($status, $text) = @_;
    print $cgi->header(-type => 'text/plain', -status => $status, -cache_control => 'no-store');
    print $text;
    exit 0;
}
