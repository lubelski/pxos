// The FreeType modules tools/fontgen.cpp needs, in place of FreeType's own
// list of every module: the TrueType driver and its sfnt tables, the
// auto-hinter, and the 1-bit and anti-aliased rasterizers. Used only when
// scripts/generate_fonts.sh builds FreeType for fontgen on the host.
FT_USE_MODULE( FT_Module_Class, autofit_module_class )
FT_USE_MODULE( FT_Driver_ClassRec, tt_driver_class )
FT_USE_MODULE( FT_Module_Class, psnames_module_class )
FT_USE_MODULE( FT_Module_Class, sfnt_module_class )
FT_USE_MODULE( FT_Renderer_Class, ft_smooth_renderer_class )
FT_USE_MODULE( FT_Renderer_Class, ft_raster1_renderer_class )
