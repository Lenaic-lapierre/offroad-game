# Les reponses de swisstopo (Monde/Source/Chemins) -> un texte simple : sorte;revetement;nom;est nord;est nord...
# S1 : chemin de 1 m, S2 : chemin de 2 m, R : route, W : itineraire de randonnee, B : bisse.
use strict; use JSON::PP; binmode STDOUT, ':utf8';
my %seen;
for my $kind (qw(strassen gewaessernetz wanderwege)) {
	for my $file (sort glob("Monde/Source/Chemins/$kind-*.json")) {
		open(my $h, '<', $file) or die $file; local $/; my $data = decode_json(<$h>);
		for my $r (@{$data->{results}}) {
			next if $seen{$kind}{$r->{id}}++;
			my $p = $r->{properties} || $r->{attributes}; my $o = $p->{objektart} // -1; my $g = $r->{geometry};
			my $k = $kind eq 'wanderwege' ? 'W' : $kind eq 'gewaessernetz' ? ($o == 0 ? 'B' : '') : $o == 15 ? 'S2' : $o == 16 ? 'S1' : ($o >= 8 && $o <= 11) ? 'R' : '';
			next unless $k;
			for my $line ($g->{type} eq 'LineString' ? $g->{coordinates} : @{$g->{coordinates}}) {
				print join(';', $k, $p->{belagsart} // 0, $kind eq 'gewaessernetz' ? ($p->{name} // '') : '', map { sprintf "%.1f %.1f", $_->[0], $_->[1] } @$line), "\n";
			}
		}
	}
}
