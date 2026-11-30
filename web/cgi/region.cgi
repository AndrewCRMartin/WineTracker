#!/usr/bin/perl
use strict;
use CGI;
use DBI;
use HTML;
use config;
    

my $cgi = new CGI;
print $cgi->header();
$::dbh = DBI->connect(config::$dbsource);
# $::url = $::cgi->self_url;


my $nRows=0;
my $nCols=0;
my @data=();

my $region = $cgi->param("region");

PrintHeader();
my $sql = ReadSQL("regiontable.sql");
my ($nRows, $nCols, $fields, @data) = RunSQL($sql);

my @headings = CreateHeadings($fields);

PrintTableHeader(@headings);
PrintRows($nRows, $nCols, @data);

PrintTableFooter();
PrintFooter();

