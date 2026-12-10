configure_file(input : 'genesis-biomes_v2.png', output : 'genesis-biomes.png', copy : true)

foreach kind : ['spruce', 'broadleaf', 'shrub', 'boulder', 'reeds', 'meadow']
    sheet = 'decor-' + kind + '.png'
    configure_file(input : sheet, output : sheet, copy : true)
endforeach
