# Native PDF printing with !Printers

`make -f Makefile.macos install-pdf` stages the PDriverPDF module, the
`pdf` backend and a generic PDF printer definition. The default output is
`build/macos/install/HardDisc4/Printing`. The build uses the neighbouring
PrinterManager checkout for its interface constants and UK resources. Set
`PRINTER_MANAGER_DIR` if that checkout is elsewhere. Set `BASIC_TOKENISE`
to the path to `riscos-basictokenise` if it is outside your PATH.

Merge the staged files into an existing Printing directory before starting
!Printers. If an older development build of PDriverPDF is resident, restart
RISC OS to load the staged module. Double-click the definition under
`PDFs.Generic.PDF` to add the printer, then choose **File** in its Connection
window. Give it an output pathname and leave **Append** off, so each job
produces one complete PDF. The Configure window sets the printer name,
paper size and colour mode. Print from an application to use PDriverPDF.

With the PDF printer selected, `SYS "PDriver_SelectDriver",-2 TO driver%`
should return 21. A print job should produce an `&ADF` file beginning
with `%PDF-`. The standard file connection is used for this integration.
