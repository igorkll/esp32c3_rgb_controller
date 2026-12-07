$fn = 100;

diameter = 130;
height = 4;
border_size = 4;

// Ступица под вал двигателя
hub_diameter = 12;
hub_height = 8;

// Вал TT-моторчика
shaft_diameter = 5.5;
shaft_flat_width = 3.7;
shaft_clearance = 0.2;
shaft_socket_depth = 7;

module shaft_socket() {
    intersection() {
        circle(d = shaft_diameter + shaft_clearance);

        square([
            shaft_diameter + shaft_clearance,
            shaft_flat_width + shaft_clearance
        ], center = true);
    }
}

difference() {
    union() {
        // Основной диск
        cylinder(h = height, d = diameter);

        // Ступица сверху диска
        translate([0, 0, height])
            cylinder(
                h = hub_height,
                d = hub_diameter
            );
    }

    // Отверстие под шпиндель
    translate([
        0,
        0,
        height + hub_height - shaft_socket_depth
    ])
        linear_extrude(height = shaft_socket_depth + 0.01)
            shaft_socket();
} 