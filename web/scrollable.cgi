#!/usr/bin/perl
use strict;
use FindBin qw( $RealBin );
use lib $RealBin;
use CGI;
use DBI;
use HTML;
use config;
    

my $cgi = new CGI;
print $cgi->header();
$::dbh = DBI->connect($config::dbsource);
# $::url = $::cgi->self_url;


my $nRows=0;
my $nCols=0;
my @data=();

PrintHeader();
my $sql = HTML::ReadSQL("fulltable.sql");
my ($nRows, $nCols, $fields, @data) = HTML::RunSQL($sql);

my @headings = HTML::CreateHeadings($fields);

HTML::PrintTableHeader(@headings);
HTML::PrintRows($nRows, $nCols, @data);

HTML::PrintTableFooter();
HTML::PrintFooter();

sub PrintHeader
{
    print <<__EOF;
    <!DOCTYPE html>
<html lang="en">
  <head>
    <meta charset="utf-8">
    <meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">
    <title>Wine Tracker</title>
    <link rel="preconnect" href="https://fonts.googleapis.com" />
    <link href="https://fonts.googleapis.com/css2?family=Fraunces:opsz,wght@9..144,500;9..144,700&family=Karla:wght@400;600&display=swap" rel="stylesheet" />
<!--    <link rel="stylesheet"
              href="https://maxcdn.bootstrapcdn.com/bootstrap/3.3.5/css/bootstrap.min.css"
              crossorigin="anonymous" />
    -->
    <link href="" rel="stylesheet" />
    <link href="navbar.css" rel="stylesheet" />
    <link href="statebutton.css" rel="stylesheet" />
    <link href="pulldown.css" rel="stylesheet" />
    <link href="table.css" rel="stylesheet" /> 
    
  </head>
  
  <body>
<!-- Fixed navbar -->
<div class="navbar">
  <ul>  
    <li class="navfont navhead"><a href='./index.html'>Wine Tracker</a></li>
    <li class="navfont "><a href='./listregions.cgi'>Region</a></li>
    <li class="navfont "><a href='./price.cgi'>Price</a></li>
    <li class="navfont "><a href='./scrollable.cgi'>In-bond</a></li>
    <li class="navfont "><a href='./scrollable.cgi'>Size</a></li>
    <li class="navfont "><a href='./scrollable.cgi'>Drink</a></li>
    <li class="navfont "><a href='./scrollable.cgi'>Vintage</a></li>
    <li class="navfont active"><a href='./scrollable.cgi'>Everything</a></li>
  </ul>
</div>

    

__EOF
}
