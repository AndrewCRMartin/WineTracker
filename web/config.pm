package config;
$config::dbname = "winetracker";
$config::dbhost = "db";
$config::dbsource = "dbi:Pg:dbname=$dbname;host=$dbhost";

# Name in the status table for wine at home. Only wine at home can be drunk, so
# only it can be removed with the 'Remove a bottle' button (wine.tt, remove.cgi).
$config::homeStatus = 'At home';

# ---- Login settings (used by Auth.pm) ----------------------------------------------
# How many days a login lasts
$config::loginDays = 365;

# 1 = logins only work from the networks listed in loginNetworks; 0 = from anywhere
$config::loginLocalOnly = 1;

# The home network(s), as address/prefix length (192.168.0.0/24 = 192.168.0.0-255)
@config::loginNetworks = ('192.168.0.0/24');

# Addresses that can never log in, even inside loginNetworks. List the proxy here:
# all visits from the internet arrive through it, so they look local.
@config::loginBlocked = ('192.168.0.200');     # proxy.stagleys.co.uk

1;
