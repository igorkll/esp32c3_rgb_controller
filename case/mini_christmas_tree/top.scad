$fn = 100;

diameter = 130;
height = 4;
border_size = 4;

tree_diameter = 80;

screw_d = 2.4;
screw_h = 20;
screw_count = 6;
screw_offset = 8;
screw_radius = (diameter / 2) - (border_size / 2);

difference() {
    cylinder(h = height, d = diameter);

    translate([0, 0, -1])
        cylinder(
            h = border_size + 2,
            d = tree_diameter
        );
    
    for (i = [0 : screw_count - 1]) {
        rotate([0, 0, i * 360 / screw_count])
            translate([screw_radius, 0, height - screw_h])
                cylinder(
                    h = screw_h + 1,
                    d = screw_d
                );
    }
}
