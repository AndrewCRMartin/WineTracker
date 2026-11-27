#!/usr/bin/perl
use CGI;

my $cgi = new CGI;
print $cgi->header();

print <<__EOF;
<!DOCTYPE html>
<html lang="en">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>Scrollable Table Example</title>
    <style>
        body {
            font-family: Arial, sans-serif;
            margin: 20px;
        }
        .table-container {
            max-height: 300px; /* Set a max height for the scrollable area */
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

<h1>Scrollable Table Example</h1>
<div class="table-container">
    <table>
        <thead>
            <tr>
                <th>Header 1</th>
                <th>Header 2</th>
                <th>Header 3</th>
                <th>Header 4</th>
                <th>Header 5</th>
            </tr>
        </thead>
        <tbody>
            <!-- Example rows -->
            <tr>
                <td>Row 1, Col 1</td>
                <td>Row 1, Col 2</td>
                <td>Row 1, Col 3</td>
                <td>Row 1, Col 4</td>
                <td>Row 1, Col 5</td>
            </tr>
            <tr>
                <td>Row 2, Col 1</td>
                <td>Row 2, Col 2</td>
                <td>Row 2, Col 3</td>
                <td>Row 2, Col 4</td>
                <td>Row 2, Col 5</td>
            </tr>
            <tr>
                <td>Row 3, Col 1</td>
                <td>Row 3, Col 2</td>
                <td>Row 3, Col 3</td>
                <td>Row 3, Col 4</td>
                <td>Row 3, Col 5</td>
            </tr>
            <tr>
                <td>Row 4, Col 1</td>
                <td>Row 4, Col 2</td>
                <td>Row 4, Col 3</td>
                <td>Row 4, Col 4</td>
                <td>Row 4, Col 5</td>
            </tr>
            <tr>
                <td>Row 5, Col 1</td>
                <td>Row 5, Col 2</td>
                <td>Row 5, Col 3</td>
                <td>Row 5, Col 4</td>
                <td>Row 5, Col 5</td>
            </tr>
            <!-- Add more rows as needed -->
            <tr>
                <td>Row 6, Col 1</td>
                <td>Row 6, Col 2</td>
                <td>Row 6, Col 3</td>
                <td>Row 6, Col 4</td>
                <td>Row 6, Col 5</td>
            </tr>
            <tr>
                <td>Row 7, Col 1</td>
                <td>Row 7, Col 2</td>
                <td>Row 7, Col 3</td>
                <td>Row 7, Col 4</td>
                <td>Row 7, Col 5</td>
            </tr>
            <tr>
                <td>Row 8, Col 1</td>
                <td>Row 8, Col 2</td>
                <td>Row 8, Col 3</td>
                <td>Row 8, Col 4</td>
                <td>Row 8, Col 5</td>
            </tr>
            <tr>
                <td>Row 9, Col 1</td>
                <td>Row 9, Col 2</td>
                <td>Row 9, Col 3</td>
                <td>Row 9, Col 4</td>
                <td>Row 9, Col 5</td>
            </tr>
            <tr>
                <td>Row 10, Col 1</td>
                <td>Row 10, Col 2</td>
                <td>Row 10, Col 3</td>
                <td>Row 10, Col 4</td>
                <td>Row 10, Col 5</td>
            </tr>
        </tbody>
    </table>
</div>

</body>
</html>
__EOF
