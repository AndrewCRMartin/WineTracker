package HTML;

@HTML::priceColumns = ();

# Index of the query's 'held' column (the wine's status), or -1 if it
# has none. That column is not shown: it shades the rows of wines that
# are not at home (class 'away').
$HTML::heldColumn = -1;
# Index of the query's 'heldat' column (the wine's location), or -1 if
# it has none. Not shown either: it is what pointing at a shaded row
# shows, the status being shown if there is no location.
$HTML::heldAtColumn = -1;
# Index of the query's 'wine' column (the wine's name), or -1 if it has
# none. In PrintWineLinkRows() it links to the wine's page; with no such
# column the column after the id has the link.
$HTML::wineColumn = -1;
# Index of the query's 'drunk' column (1 if the wine is all drunk,
# otherwise 0), or -1 if it has none. Not shown: it shades the rows of
# wines all drunk (class 'drunk').
$HTML::drunkColumn = -1;

sub Include
{
    my($file) = @_;
    my $text = `cat $file`;
    print $text;
}

sub CreateHeadings
{
    my ($fieldList) = @_;
    my @headings = split(/\,/, $fieldList);
    my @theHeadings = ();
    my $column = 0;
    foreach my $heading (@headings)
    {
        $heading =~ s/\s//g;
        if($heading eq "held")
        {
            $HTML::heldColumn = $column;
        }
        elsif($heading eq "heldat")
        {
            $HTML::heldAtColumn = $column;
        }
        elsif($heading eq "drunk")
        {
            $HTML::drunkColumn = $column;
        }
        elsif($heading ne "id")
        {
            $HTML::wineColumn = $column if($heading eq "wine");
            push @HTML::priceColumn, $column if($heading =~ "price");
            $heading =~ s/([\w']+)/\u\L$1/;
            $heading =~ tr/_/ /;                  # current_price: Current price
            push @theHeadings, $heading;
        }
        $column++;
    }
    return(@theHeadings);
}

sub ReadSQL
{
    my($file) = @_;
    my $sql = `cat $file`;
    $sql =~ s/[\r\n]/ /g;
    $sql =~ s/\s+/ /g;
    return($sql);
}

sub ReadSQLParts
{
    my($file)   = @_;
    my @select  = ();
    my @from    = ();
    my @where   = ();
    my @orderby = ();
    my $aPart;
    
    if(open(my $fp, '<', $file))
    {
        while(<$fp>)
        {
            $aPart = \@select  if(/SELECT/);
            $aPart = \@from    if(/FROM/);
            $aPart = \@where   if(/WHERE/);
            $aPart = \@orderby if(/ORDER BY/);

            push(@$aPart, $_);
        }
        close ($fp);
    }
    else
    {
        die "Can't find SQL file: $file";
    }
    return(\@select, \@from, \@where, \@orderby);
}

sub BuildSQL
{
    my($aSelect, $aFrom, $aWhere, $aOrderBy) = @_;
    my $sql = '';

    foreach my $part ($aSelect, $aFrom, $aWhere, $aOrderBy)
    {
        foreach my $line (@$part)
        {
            $sql .= $line;
        }
    }
    return($sql);
}

sub RunSQL
{
    my($sql, @params) = @_;
    my $nrows = 0;
    my $ncols = 0;
    my @results = ();
    my $fieldList = '';
    
    my $sth = $::dbh->prepare($sql);
    if($sth)
    {
        my $ok = 0;
        if(scalar(@params))
        {
            for(my $i=0; $i<scalar(@params); $i++)
            {
                $ok = $sth->bind_param($i+1, $params[$i]);
                return(0) if(!$ok);
            }
            return(0) if(!($sth->execute(@params)));
        }
        else
        {
            return(0) if(!($sth->execute()));
        }
        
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
    my($data, $wineID) = @_;
    if($wineID >= 0)
    {
        print "<td><a href='./wine.cgi?id=$wineID'>$data</a></td>";
    }
    else
    {
        print "<td>$data</td>";
    }
}

sub PrintPriceCell
{
    my($data, $wineID) = @_;
    my $price = "-";
    if(scalar($data) != 0)
    {
        $price = sprintf("&pound;%.2f", $data);
    }
    
    if($wineID >= 0)
    {
        print "<td><a href='./wine.cgi?id=$wineID'>$price</a></td>";
    }
    else
    {
        print "<td>$price</td>";
    }
}

sub PrintTableHeader
{
    my(@headings) = @_;
    
    print <<__EOF;
<div class="table-container">
    <table>
__EOF
    if(scalar(@headings))
    {
        print <<__EOF;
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
}

sub PrintRows
{
    my($nRows, $nCols, @data) = @_;
    my $withLink=0;
    for(my $row=0; $row<$nRows; $row++)
    {
        PrintRow($row, $nCols, $withLink, @data);
    }
}

sub PrintWineLinkRows
{
    my($nRows, $nCols, @data) = @_;
    my $withLink=1;
    for(my $row=0; $row<$nRows; $row++)
    {
        PrintRow($row, $nCols, $withLink, @data);
    }
}

# Prints a row of data. With $withLink, the first column is the wine's
# id, which is not shown: the wine's name (see $HTML::wineColumn) links
# to the wine's page instead.
sub PrintRow
{
    my($row, $nCols, $withLink, @data) = @_;
    my $linkCol = ($HTML::wineColumn >= 0) ? $HTML::wineColumn : 1;
    print RowTag($data[$row]) . "\n";
    for(my $col=0; $col<$nCols; $col++)
    {
        my $wineID = -1;

        next if(($col == $HTML::heldColumn) ||
                ($col == $HTML::heldAtColumn) ||
                ($col == $HTML::drunkColumn) ||
                ($withLink && ($col == 0)));
        $wineID = $data[$row][0] if($withLink && ($col == $linkCol));

        if(grep(/^$col$/, @HTML::priceColumn))
        {
            PrintPriceCell($data[$row][$col], $wineID);
        }
        else
        {
            PrintCell($data[$row][$col], $wineID);
        }
    }
    print("\n</tr>\n");
}

# Returns the classes of a row of data, as a list: 'away' for a wine not
# at home (see $HTML::heldColumn) and 'drunk' for a wine all drunk (see
# $HTML::drunkColumn).
sub RowClasses
{
    my($aRow)   = @_;
    my @classes = ();

    if($HTML::heldColumn >= 0)
    {
        my $held = $$aRow[$HTML::heldColumn];
        push(@classes, 'away') if(!defined($held) || ($held ne 'At home'));
    }
    if(($HTML::drunkColumn >= 0) && $$aRow[$HTML::drunkColumn])
    {
        push(@classes, 'drunk');
    }
    return(@classes);
}

# Returns the <tr> tag for a row of data. A wine not at home or all
# drunk (see RowClasses()) is shaded and, when hovered over, says where
# it is (its location if there is one, otherwise its status) or that it
# is all drunk.
sub RowTag
{
    my($aRow)   = @_;
    my @classes = RowClasses($aRow);
    my $title   = '';

    return("<tr>") if(!scalar(@classes));
    if(grep(/^away$/, @classes))
    {
        my $at = ($HTML::heldAtColumn >= 0) ?
                 $$aRow[$HTML::heldAtColumn] : '';
        $title = $$aRow[$HTML::heldColumn];
        $title = $at if(defined($at) && ($at ne ''));
        $title = 'Not at home' if(!defined($title) || ($title eq ''));
    }
    $title = 'All drunk' if(grep(/^drunk$/, @classes));
    $title =~ s/&/&amp;/g;
    $title =~ s/'/&#39;/g;
    $title =~ s/</&lt;/g;
    return("<tr class='" . join(' ', @classes) . "' title='$title'>");
}

# Returns the number of rows of data that have the given class (see
# RowClasses()).
sub CountRows
{
    my($class, $nRows, @data) = @_;
    my $count = 0;

    for(my $row=0; $row<$nRows; $row++)
    {
        $count++ if(grep(/^$class$/, RowClasses($data[$row])));
    }
    return($count);
}

# Prints the line above a table: $text, then (if $nShaded rows have the
# class $class, or always if $always is set) a key to the shading,
# saying they are $what, and a button to hide or show them
# (rowtoggle.js, which remembers the choice under $key). $text and $what
# must already be HTML.
sub PrintTableKey
{
    my($text, $nShaded, $class, $what, $key, $always) = @_;

    if(!$nShaded && !$always)
    {
        print("<p class='tablekey'>$text</p>\n");
        return;
    }
    print("<div class='tablekey'><span><span class='rowkey'></span> " .
          "Shaded: $what. $text</span>\n" .
          "<button type='button' class='rowtoggle' aria-pressed='false' " .
          "data-rows='$class' data-what='$what' data-key='$key' " .
          "hidden>Hide $what</button></div>\n");
}

sub PrintTableFooter
{
    print <<__EOF;
        </tbody>
    </table>
</div>
__EOF
}

# Starts a page's content (see page.css): the column it sits in, and the
# heading line with $title on the left and a Go back button on the
# right. If $wide is true the column is as wide as the window, not the
# width of the home page. End it with PrintPageEnd().
sub PrintPageTop
{
    my ($title, $wide) = @_;
    my $class = $wide ? 'wrap wide' : 'wrap';

    print <<__EOF;
<div class="$class">
<div class="top">
    <h1>$title</h1>
    <a class="back" href="#" onclick="window.history.back();">Go back</a>
</div>
__EOF
}

# Ends the content started by PrintPageTop()
sub PrintPageEnd
{
    print("</div>\n");
}

sub PrintFooter
{
    my $footer = `cat footer.tt`;
    print $footer;
}

1;
