package config;
# Settings for the web pages. Any of them can be changed for one computer in .htconfig.pl,
# in the folder the pages are installed in (install.sh writes it; see INSTALL.md), which
# 'make install' never replaces. Its name starts with .ht, so the web server never sends it.

# The database, and the computer it is on ('' for this one, through its local socket)
$config::dbname = "winetracker";
$config::dbhost = "db";

# Name in the status table for wine at home. Only wine at home can be drunk, so
# only it can be removed with the 'Remove a bottle' button (wine.tt, remove.cgi).
$config::homeStatus = 'At home';

# ---- In-bond page (inbond.cgi) -----------------------------------------------------
# Name in the status table for wine in bond
$config::bondStatus = 'In bond';

# What bringing wine out of bond costs (the duty rate, the strength assumed for every
# wine, VAT, and the litres in each bottle size) is not set here: it is kept in the
# database, shared with winemanager, and changed on winemanager's Config tab.

# ---- Login settings (used by Auth.pm) ----------------------------------------------
# How many days a login lasts
$config::loginDays = 365;

# 1 = logins only work from the networks listed in loginNetworks; 0 = from anywhere
$config::loginLocalOnly = 1;

# The home network(s), as address/prefix length (192.168.0.0/24 = 192.168.0.0-255).
# This and loginBlocked are normally set on winemanager's Setup tab, which writes them
# (and dbname and dbhost) to .htconfig.pl.
@config::loginNetworks = ('192.168.0.0/24');

# Addresses that can never log in, even inside loginNetworks. List the proxy here:
# all visits from the internet arrive through it, so they look local.
@config::loginBlocked = ('192.168.0.200');     # proxy.stagleys.co.uk

# ---- Settings for this computer, and the database connection -----------------------
{
    my $local = __FILE__;
    $local =~ s{[^/]*$}{.htconfig.pl};
    if(-e $local)
    {
        do $local;
        die "Error in $local: $@" if $@;
    }
}
$config::dbsource = "dbi:Pg:dbname=$config::dbname" .
                    (($config::dbhost // '') ne '' ? ";host=$config::dbhost" : '');

1;
