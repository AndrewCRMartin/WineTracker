#!/usr/bin/perl
use strict;
use CGI;
use DBI;

my $dbname = "winetracker";
my $dbhost = "db";
my $dbsource = "dbi:Pg:dbname=$dbname;host=$dbhost";
    

my $cgi = new CGI;
print $cgi->header();
$::dbh = DBI->connect($dbsource);
# $::url = $::cgi->self_url;


my $nRows=0;
my $nCols=0;
my @data=();

PrintHeader();
my $sql = ReadSQL("fulltable.sql");
my ($nRows, $nCols, $fields, @data) = RunSQL($sql);

my @headings = CreateHeadings($fields);

PrintTableHeader(@headings);
PrintRows($nRows, $nCols, @data);

PrintTableFooter();
PrintFooter();

sub CreateHeadings
{
    my ($fieldList) = @_;
    my @headings = split(/\,/, $fieldList);

    foreach my $heading (@headings)
    {
        $heading =~ s/([\w']+)/\u\L$1/;
    }
    return(@headings);
}

sub ReadSQL
{
    my($file) = @_;
    my $sql = `cat $file`;
    $sql =~ s/[\r\n]/ /g;
    $sql =~ s/\s+/ /g;
    return($sql);
}

sub RunSQL
{
    my($sql) = @_;
    my $nrows = 0;
    my $ncols = 0;
    my @results = ();
    my $fieldList = '';
    
    my $sth = $::dbh->prepare($sql);
    if($sth && $sth->execute())
    {
        $fieldList = join(',', @{ $sth->{NAME_lc} });
        while(my @fields = $sth->fetchrow_array)
        {
            $ncols = scalar(@fields) if($ncols==0);

            my $col = 0;
            foreach my $field (@fields)
            {
                $results[$nrows][$col++] = $field;
            }
            $nrows++;
        }
    }
    return($nrows, $ncols, $fieldList, @results);
}

sub PrintCell
{
    my($data) = @_;
    print "<td>$data</td>";
}

sub PrintHeader
{
print <<__EOF;
<!DOCTYPE html>
<html lang="en">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>Full Data</title>
    <style>
        body {
            font-family: Arial, sans-serif;
            margin: 20px;
        }
        .table-container {
            max-height: calc(100vh - 100px); /* Set a max height for the scrollable area */
            overflow-y: auto; /* Enable vertical scrolling */
            border: 1px solid #ccc; /* Add a border for aesthetics */
        }
        table {
            width: 100%;
            border-collapse: collapse;
        }
        th, td {
            border: 1px solid #999;
            padding: 8px;
            text-align: left;
        }
        th {
            background-color: #f2f2f2;
        }
    </style>
</head>
<body>
    <h1>Wine Tracker</h1>
__EOF
}


sub PrintTableHeader
{
    my(@headings) = @_;
    
    print <<__EOF;
<div class="table-container">
    <table>
        <thead>
            <tr>
__EOF
    foreach my $heading (@headings)
    {
        print "<th>$heading</th>\n";
    }
    print <<__EOF;
        </tr>
        </thead>
    <tbody>
__EOF
}

sub PrintRowsOLD
{
    my($nRows, $nCols) = @_;
    
    for(my $row=0; $row<$nRows; $row++)
    {
        PrintRow($row, $nCols);
    }
}

sub PrintRowsOLD
{
    my($nRows, $nCols) = @_;
    
    for(my $row=0; $row<$nRows; $row++)
    {
        PrintRow($row, $nCols);
    }
}

sub PrintRows
{
    my($nRows, $nCols, @data) = @_;
    
    for(my $row=0; $row<$nRows; $row++)
    {
        PrintRow($row, $nCols, @data);
    }
}

sub PrintRow
{
    my($row, $nCols, @data) = @_;

    print "<tr>\n";
    for(my $col=0; $col<$nCols; $col++)
    {
        PrintCell($data[$row][$col]);
    }
    print("\n</tr>\n");
}
sub PrintRowOLD
{
    my($row, $nCols) = @_;

    print "<tr>\n";
    for(my $col=0; $col<$nCols; $col++)
    {
        PrintCell("Row $row, Col $col");
    }
    print("\n<tr>\n");
}

sub PrintTableFooter
{
    print <<__EOF;
        </tbody>
    </table>
</div>
__EOF
}

sub PrintFooter
{
    print <<__EOF;
</body>
</html>
__EOF
}
