package HTML;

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
    my($data) = @_;
    print "<td>$data</td>";
}

sub PrintHeader
{
    my $header = `cat header.inc`;
    print $header;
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
