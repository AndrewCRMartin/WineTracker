package HTML;

@HTML::priceColumns = ();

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
        if($heading ne "id")
        {
            push @HTML::priceColumn, $column if($heading =~ "price");
            $heading =~ s/([\w']+)/\u\L$1/;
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
        print "<td><a href='$wineID'>$price</a></td>";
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

sub PrintRow
{
    my($row, $nCols, $withLink, @data) = @_;
    my $wineID = -1;
    print "<tr>\n";
    for(my $col=0; $col<$nCols; $col++)
    {
        if($withLink && ($col == 0))
        {
            $wineID = $data[$row][0];
        }
        else
        {
            if(grep(/^$col$/, @HTML::priceColumn))
            {
                PrintPriceCell($data[$row][$col], $wineID);
            }
            else
            {
                PrintCell($data[$row][$col], $wineID);
            }
            $wineID = -1;
        }
    }
    print("\n</tr>\n");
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
    my $footer = `cat footer.tt`;
    print $footer;
}

1;
