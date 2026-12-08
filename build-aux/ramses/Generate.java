package org.pok.ramses;

import java.nio.file.Path;
import org.eclipse.core.resources.*;
import org.eclipse.core.runtime.NullProgressMonitor;
import org.eclipse.equinox.app.*;
import org.eclipse.emf.common.util.URI;
import org.eclipse.emf.ecore.resource.Resource;
import org.eclipse.xtext.resource.XtextResourceSet;
import fr.mem4csd.ramses.core.ramsesviewmodel.*;
import org.osate.xtext.aadl2.Aadl2StandaloneSetup;

public final class Generate implements IApplication {
    @Override public Object start(IApplicationContext context) throws Exception {
        var args = (String[]) context.getArguments().get(IApplicationContext.APPLICATION_ARGS);
        var monitor = new NullProgressMonitor();
        var ws = ResourcesPlugin.getWorkspace();
        var description = ws.getDescription();
        description.setAutoBuilding(false);
        ws.setDescription(description);
        var project = ws.getRoot().getProject("queue");
        project.create(ws.loadProjectDescription(ws.getRoot().getLocation().append("queue/.project")), monitor);
        project.open(monitor);
        project.refreshLocal(IResource.DEPTH_INFINITE, monitor);
        var location = project.getLocation().toFile().toPath();
        Aadl2StandaloneSetup.doSetup();
        var model = RamsesWorkflowViewModel.INSTANCE;
        model.setResourceSet(new XtextResourceSet() {
            @Override public Resource getResource(URI uri, boolean load) {
                if (uri.toString().equals("platform:/plugin/fr.mem4csd.ramses.core/"
                        + "ramses/core/workflows/compile_codegen_core.workflow")) {
                    uri = URI.createURI("platform:/plugin/org.pok.ramses/skip-build.workflow");
                }
                // RAMSES writes the refined model to disk, then reloads it
                // as a file URI. OSATE resolves AADL properties in the project.
                if (uri.isFile() && "aadl".equals(uri.fileExtension())) {
                    var path = Path.of(uri.toFileString());
                    if (path.startsWith(location.resolve("output"))) {
                        try {
                            project.refreshLocal(IResource.DEPTH_INFINITE, monitor);
                        } catch (org.eclipse.core.runtime.CoreException e) {
                            throw new IllegalStateException(e);
                        }
                        uri = URI.createPlatformResourceURI(
                            "/queue/" + location.relativize(path), true);
                    }
                }
                return super.getResource(uri, load);
            }
        });
        var config = RamsesviewmodelFactory.eINSTANCE.createRamsesConfiguration();
        config.setTargetId(model.getAvailableGenerators().keySet().iterator().next());
        config.setOutputDirectory(location.resolve("output").toFile());
        config.getPropertyMap().put("pok", args[0]);
        model.getResourceSet().getResource(URI.createPlatformResourceURI("/queue/model.aadl", true), true);
        var source = model.getResourceSet().getResource(
            URI.createPlatformResourceURI("/queue/model_ramses.aadl", true), true);
        model.executeWorkflow(config, source, "node.ramses", monitor);
        return EXIT_OK;
    }

    @Override public void stop() {}
}
